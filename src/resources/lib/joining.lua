-- Merging a branch into the checked out one, and rebasing that one onto another: from the Branches view. What has
-- conflicts waits in Changes.
local app = require "lib.app"
local branches = require "lib.branches"
local cells = require "lib.cells"
local changes = require "lib.changes"
local format = require "lib.format"
local question = require "lib.question"
local repo = require "lib.repo"
local tell = require "lib.tell"
local work = require "lib.work"

local M = {}

--- Shows the conflicts a merge or a rebase came to, and says what to do with them. `result`: a GitPulled.
function M.showConflicts(result)
    changes.show()
    app.state.changes = "files"
    changes.toFirst() -- where the conflicts are
    work.stay() -- a quit that waited for this would hide it
    local what, c = "merge", "commits"
    if result.result == "rebaseConflicts" then what, c = "rebase", "continues" end
    if result.resolved then
        return tell.long(("The %s had conflicts, and git resolved them as you did before. Look at the files, then c %s.")
            :format(what, c))
    end
    if #result.files == 0 then
        return tell.long(("The %s has stopped: c %s it, x aborts it"):format(what, c))
    end
    tell.long(("The %s has conflicts in %s. Resolve them in an editor, mark each with Space, then c %s.")
        :format(what, format.count(#result.files, "file"), c))
end

-- The selected branch or tag, if it is another one.
local function selected()
    local row = branches.cursor.item()
    return app.state.view == "branches" and row and row.ref and not row.ref.current and row.ref or nil
end

local function selectedName()
    local ref = selected()
    return ref and ref.kind .. " " .. ref.name or ""
end

--- Whether there is something to merge or to rebase onto, and a branch for it.
function M.canStart()
    local info = repo.info.value
    return selected() ~= nil and info ~= nil and info.branch ~= "" and info.head ~= "" and not repo.unfinished()
end

-- Asks git how far apart the two are, then calls ask(ref, its name, the branch's name, distance, checkout) when there is
-- something to do. `checkout`: the branch and its commit, which are what the question is about.
local function start(ask)
    local ref, info = selected(), repo.info.value
    if not ref or not info or repo.isTaken() then return end
    local unfinished = repo.unfinished()
    if unfinished then return tell.why(unfinished) end
    if info.branch == "" then return tell.why "HEAD is on no branch: switch to one first" end
    local name, mine = cells.clean(ref.name), cells.clean(info.branch)
    local checkout = { branch = info.branch, id = info.head }
    question.after(git:distance(ref.kind, ref.name), selectedName, function(distance)
        if distance.theirs == 0 then return tell.why(("%s has all of %s already"):format(mine, name)) end
        ask(ref, name, mine, distance, checkout)
    end)
end

local function done(told)
    return function(result)
        if result.result == "conflicts" or result.result == "rebaseConflicts" then return M.showConflicts(result) end
        snackbar(told)
    end
end

--- Merges the selected branch into the checked out one, after a question.
function M.merge()
    start(function(ref, name, mine, distance, checkout)
        local theirs = format.count(distance.theirs, "commit")
        local form = distance.ours == 0 and "%s of %s. %s has none of its own, so it just moves forward."
            or distance.theirs == 1 and "%s of %s. It comes into %s with a merge commit."
            or "%s of %s. They come into %s with a merge commit."
        question.confirm {
            title = ("Merge into %s?"):format(mine), text = form:format(theirs, name, mine),
            answer = "Merge", byEnter = true,
            job = {
                doing = "Merging", movesHead = true,
                ask = function() return git:mergeIn(ref.kind, ref.name, checkout) end,
                done = done(("Merged %s into %s"):format(name, mine)),
                failed = tell.failure("Git couldn't merge " .. name),
            },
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
    start(function(ref, name, mine, distance, checkout)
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
        question.confirm {
            title = ("Rebase %s?"):format(mine), text = text,
            answer = "Rebase", byEnter = distance.pushed == 0,
            job = {
                doing = "Rebasing", movesHead = true,
                ask = function() return git:rebaseOnto(ref.kind, ref.name, checkout) end,
                done = done(("Rebased %s onto %s"):format(mine, name)),
                failed = tell.failure("Git couldn't rebase " .. mine),
            },
        }
    end)
end

-- What goes on with the rebase that waits, for lib/work.lua. `step`: the one it has stopped at, as it was shown.
local function goingOn(skip, step)
    return {
        doing = "Rebasing", movesHead = true,
        ask = function() return git:continueRebase(skip, step) end,
        done = done "The rebase is done", failed = tell.failure "The rebase couldn't go on",
    }
end

--- Goes on with the rebase that waits.
function M.continue()
    if not repo.isRebasing() or repo.isTaken() then return end
    local conflict = changes.conflict()
    if conflict then return tell.why(conflict .. " X leaves this commit out.") end
    work.start(goingOn(false, repo.info.value.step))
end

--- Whether the rebase has stopped at a commit's conflicts, which it can go on without. Where it stopped as its list of
--- steps says (`edit`, `break`, `exec`) there is nothing to leave out: git would only throw away what isn't committed.
function M.canSkip() return repo.isRebasing() and not repo.info.value.paused end

--- Goes on without the commit the rebase is at, if that is meant.
function M.skip()
    if not repo.isRebasing() or repo.isTaken() then return end
    if not M.canSkip() then
        return tell.why("The rebase has stopped where its list of steps says so, not at a commit with conflicts: "
            .. "there is nothing to leave out. c goes on.")
    end
    local step, steps = repo.info.value.step, repo.info.value.steps
    question.confirm {
        title = "Leave this commit out?",
        text = ("The rebase goes on without commit %d of %d, which it has stopped at: its changes won't be in the "
            .. "branch. What you resolved or changed for it is lost."):format(step, steps),
        answer = "Leave it out", job = goingOn(true, step),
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
    question.confirm {
        title = ("Abort the %s?"):format(what),
        text = (what == "merge" and "Its files" or "The branch and the files")
            .. " go back to how they were before it. What you changed, resolved or staged in them since then is lost. "
            .. "Your commits stay.",
        answer = "Abort the " .. what,
        job = {
            doing = "Aborting the " .. what, movesHead = true, ask = ask,
            done = function() snackbar(("The %s was aborted"):format(what)) end,
            failed = tell.failure("Git couldn't abort the " .. what),
        },
    }
end

return M
