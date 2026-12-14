-- Merging a branch into the checked out one, and rebasing that one onto another: from the Branches view. What has
-- conflicts waits in Changes.
local app = require "lib.app"
local branches = require "lib.branches"
local cells = require "lib.cells"
local changes = require "lib.changes"
local format = require "lib.format"
local problem = require "lib.problem"
local question = require "lib.question"
local repo = require "lib.repo"
local work = require "lib.work"

local M = {}

local LONG = 12000 -- ms, for what has to be read while it is done

local function say(text) snackbar(text, { duration = 6000 }) end
local function failed(title) return function(text) problem.show(title, text) end end

--- Shows the conflicts a merge or a rebase came to, and says what to do with them. `result`: a GitPulled.
function M.showConflicts(result)
    changes.show()
    app.state.changes = "files"
    changes.cursor.to(1) -- they are first
    if #result.files == 0 then
        return snackbar("The rebase has stopped: c continues it, x aborts it", { duration = LONG })
    end
    local rebase = result.result == "rebaseConflicts"
    snackbar(("The %s has conflicts in %s. Resolve them in an editor, mark each with Space, then c %s.")
        :format(rebase and "rebase" or "merge", format.count(#result.files, "file"), rebase and "continues" or "commits"),
        { duration = LONG })
end

-- The selected branch or tag, if it is another one.
local function selected()
    local row = branches.cursor.item()
    return app.state.view == "branches" and row and row.ref and not row.ref.current and row.ref or nil
end

--- Whether there is something to merge or to rebase onto, and a branch for it.
function M.canStart()
    local info = repo.info.value
    return selected() ~= nil and info ~= nil and info.branch ~= "" and info.head ~= "" and not repo.unfinished()
end

-- Asks git how far apart the two are, then calls ask(ref, its name, the branch's name, distance, info) when there is
-- something to do. `info`: the repository's as it was then, for what is asked is about that HEAD.
local function start(ask)
    local ref, info = selected(), repo.info.value
    if not ref or not info or repo.isTaken() then return end
    local unfinished = repo.unfinished()
    if unfinished then return say(unfinished) end
    if info.branch == "" then return say "HEAD is on no branch: switch to one first" end
    local name, mine = cells.clean(ref.name), cells.clean(info.branch)
    git:distance(ref.kind, ref.name):next(function(distance)
        local now = selected() -- a refresh brings new tables
        if app.state.box ~= "" or not now or now.name ~= ref.name or now.kind ~= ref.kind then return end
        if distance.theirs == 0 then return say(("%s has all of %s already"):format(mine, name)) end
        ask(ref, name, mine, distance, info)
    end, function(text) say(tostring(text)) end)
end

local function done(told)
    return function(result)
        if result.result == "conflicts" or result.result == "rebaseConflicts" then return M.showConflicts(result) end
        snackbar(told)
    end
end

--- Merges the selected branch into the checked out one, after a question.
function M.merge()
    start(function(ref, name, mine, distance, info)
        local theirs = format.count(distance.theirs, "commit")
        local form = distance.ours == 0 and "%s of %s. %s has none of its own, so it just moves forward to them."
            or "%s of %s. They come into %s with a merge commit."
        question.ask {
            title = ("Merge into %s?"):format(mine), text = form:format(theirs, name, mine),
            answers = { { text = "Merge", run = function()
                if work.isTaken() then return end
                work.run {
                    doing = "Merging", movesHead = true,
                    ask = function() return git:mergeIn(ref.kind, ref.name) end,
                    done = done(("Merged %s into %s"):format(name, mine)), failed = failed("Git couldn't merge " .. name),
                }
            end } },
            first = 1,
        }
    end)
end

-- "It is", "They are" or "2 of them are", of the commits a remote has.
local function whichPushed(distance)
    if distance.pushed == distance.ours then return distance.ours == 1 and "It is" or "They are" end
    return ("%d of them %s"):format(distance.pushed, distance.pushed == 1 and "is" or "are")
end

--- Makes the checked out branch's commits again on top of the selected one, after a question.
function M.rebase()
    start(function(ref, name, mine, distance, info)
        local text
        if distance.ours == 0 then
            text = ("%s has no commits of its own, so it just moves forward by %s of %s."):format(mine,
                format.count(distance.theirs, "commit"), name)
        else
            text = ("%s of %s %s made again, on top of %s."):format(format.count(distance.ours, "commit"), mine,
                distance.ours == 1 and "is" or "are", name)
        end
        if distance.pushed > 0 then
            text = text .. ("\n\n%s pushed already. What is made again needs a force push, which P offers.")
                :format(whichPushed(distance))
        end
        question.ask {
            title = ("Rebase %s?"):format(mine), text = text,
            answers = { { text = "Rebase", run = function()
                if work.isTaken() then return end
                work.run {
                    doing = "Rebasing", movesHead = true,
                    ask = function() return git:rebaseOnto(ref.kind, ref.name) end,
                    done = done(("Rebased %s onto %s"):format(mine, name)), failed = failed("Git couldn't rebase " .. mine),
                }
            end } },
            first = distance.pushed == 0 and 1 or nil,
        }
    end)
end

-- `step`: the one the rebase has stopped at, as it was shown.
local function goOn(skip, step)
    work.run {
        doing = "Rebasing", movesHead = true,
        ask = function() return git:continueRebase(skip) end,
        done = done "The rebase is done", failed = failed "The rebase couldn't go on",
    }
end

--- Goes on with the rebase that waits.
function M.continue()
    if not repo.isRebasing() or repo.isTaken() then return end
    if changes.count("Conflicts") > 0 then
        return say "A conflict is left: resolve it in an editor, then mark it with Space. X leaves this commit out."
    end
    goOn(false, repo.info.value.step)
end

--- Goes on without the commit the rebase is at, if that is meant.
function M.skip()
    if not repo.isRebasing() or repo.isTaken() then return end
    local step, steps = repo.info.value.step, repo.info.value.steps
    question.ask {
        title = "Leave this commit out?",
        text = ("The rebase goes on without commit %d of %d, which it has stopped at: its changes won't be in the branch. "
            .. "What you resolved or changed for it is lost."):format(step, steps),
        answers = { { text = "Leave it out", run = function()
            if not work.isTaken() then goOn(true, step) end
        end } },
    }
end

-- What x ends: its name and git's call, nil for nothing.
local function unfinished()
    if repo.isMerging() then return "merge", function() return git:abortMerge() end end
    if repo.isRebasing() then return "rebase", function() return git:abortRebase() end end
end

--- "abort merge" or "abort rebase", nil for nothing.
function M.abortVerb()
    local what = unfinished()
    return what and "abort " .. what
end

--- Undoes a merge that isn't committed or a rebase that isn't done, if that is meant.
function M.abort()
    local what, ask = unfinished()
    if not what or repo.isTaken() then return end
    question.ask {
        title = ("Abort the %s?"):format(what),
        text = (what == "merge" and "Its files" or "The branch and the files") .. " go back to how they were before it. "
            .. "What you changed, resolved or staged in them since then is lost. Your commits stay.",
        answers = { { text = "Abort the " .. what, run = function()
            if work.isTaken() then return end
            work.run {
                doing = "Aborting the " .. what, movesHead = true, ask = ask,
                done = function() snackbar(("The %s was aborted"):format(what)) end,
                failed = failed("Git couldn't abort the " .. what),
            }
        end } },
    }
end

return M
