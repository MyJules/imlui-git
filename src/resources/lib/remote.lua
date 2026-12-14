-- Fetching, pulling and pushing.
local app = require "lib.app"
local changes = require "lib.changes"
local format = require "lib.format"
local problem = require "lib.problem"
local question = require "lib.question"
local repo = require "lib.repo"
local work = require "lib.work"

local M = {}

local function say(text) snackbar(text, { duration = 6000 }) end

local function failed(title) return function(text) problem.show(title, text) end end

--- What is awaited and how far it is, "" for nothing.
function M.news()
    if not work.isTalking() then return "" end
    return git.progress ~= "" and ("%s: %s"):format(work.doing(), git.progress) or work.doing() .. "..."
end

-- What can be done now, as the keys' line says it.
function M.canFetch() return repo.info.value ~= nil and #repo.info.value.remotes > 0 end
function M.canPull()
    local info = repo.info.value
    return M.canFetch() and info.branch ~= "" and info.upstream ~= "" and not info.merging
end
function M.canPush()
    local info = repo.info.value
    return M.canFetch() and info.branch ~= "" and info.head ~= ""
end

local function noRemote()
    if not repo.info.value or M.canFetch() then return false end
    say "There is no remote: `git remote add` names one"
    return true
end

function M.fetch()
    if work.isTaken() or noRemote() then return end
    work.run {
        doing = "Fetching", talks = true, ask = function() return git:fetch(true) end,
        done = function() snackbar "Fetched" end, failed = failed "Git couldn't fetch",
    }
end

-- What came of bringing in the upstream's commits.
local integrate
local function integrated(result)
    local upstream = repo.info.value.upstream
    local theirs = format.count(result.behind, "commit")
    if result.result == "upToDate" then
        snackbar("Nothing new on " .. upstream)
    elseif result.result == "fastForward" then
        snackbar(("%s from %s"):format(theirs, upstream))
    elseif result.result == "merged" then
        snackbar(("Merged %s from %s"):format(theirs, upstream))
    elseif result.result == "rebased" then
        snackbar(("Rebased onto %s"):format(upstream))
    elseif result.result == "conflicts" then
        changes.show()
        app.state.changes = "files"
        changes.cursor.index = 1 -- the conflicts are first
        snackbar(("The merge has conflicts in %s. Resolve them in an editor, mark each with Space, then c commits.")
            :format(format.count(#result.files, "file")), { duration = 12000 })
    elseif result.result == "rebaseConflicts" then
        problem.show("The rebase was undone", ("It has conflicts in %s:\n  %s\n\nEverything is as it was before. "
            .. "Pull again and choose Merge: there you can resolve them."):format(
            format.count(#result.files, "file"), table.concat(result.files, "\n  ")))
    else
        local function by(way) return function() integrate(way) end end
        question.ask {
            title = "Merge or rebase?",
            text = ("%s and %s went apart: %s here, %d there.\n\nMerge joins them with a merge commit. Rebase makes "
                .. "yours again, on top of theirs."):format(repo.head(), upstream, format.count(result.ahead, "commit"),
                result.behind),
            answers = { { text = "Merge", run = by "merge" }, { text = "Rebase", run = by "rebase" } },
            first = result.usual == "rebase" and 2 or 1,
        }
    end
end

function integrate(way)
    if work.isTaken() then return end
    work.run {
        doing = way == "rebase" and "Rebasing" or "Merging", ask = function() return git:integrate(way) end,
        done = integrated, failed = failed(way == "rebase" and "Git couldn't rebase" or "Git couldn't merge"),
    }
end

function M.pull()
    if work.isTaken() or noRemote() then return end
    local info = repo.info.value
    if not info then return end
    if info.branch == "" then return say "HEAD is on no branch, so there is nothing to pull into" end
    if info.upstream == "" then return say(info.branch .. " has no upstream to pull from: Shift+P publishes it") end
    if info.merging then return say "Finish the merge first: commit it or abort it" end
    work.run {
        doing = "Pulling", talks = true,
        ask = async(function()
            await(git:fetch(false))
            work.endTalk()
            return await(git:integrate("ask"))
        end),
        done = integrated, failed = failed "Git couldn't pull",
    }
end

local function push(plan)
    if work.isTaken() then return end
    local target = plan.remote .. "/" .. plan.target
    work.run {
        doing = "Pushing", talks = true, ask = function() return git:push(plan) end,
        done = function() snackbar("Pushed to " .. target) end, failed = failed "Git couldn't push",
    }
end

--- Says what would go where, and pushes it once that is confirmed.
function M.push()
    if work.isTaken() or noRemote() then return end
    git:pushPlan():next(function(plan)
        if app.state.box ~= "" then return end
        local count, target = format.count(plan.commits, "commit"), plan.remote .. "/" .. plan.target
        if not plan.publish then
            if plan.commits == 0 then return say(target .. " has everything already") end
            return question.ask {
                title = "Push", text = ("%s to %s"):format(count, target),
                answers = { { text = "Push", run = function() push(plan) end } }, first = 1,
            }
        end
        local several, chosen = #plan.remotes > 1, 1
        for i, name in ipairs(plan.remotes) do if name == plan.remote then chosen = i end end
        question.ask {
            title = "Publish " .. plan.branch,
            text = several and "It isn't on a remote yet. Publish it under the same name to:"
                or ("It isn't on a remote yet: %s to %s, which will be its upstream."):format(
                    plan.commits > 0 and count or "its name goes, without new commits,", target),
            choices = several and plan.remotes or nil, chosen = chosen,
            answers = { { text = "Publish", run = function(remote)
                plan.remote = remote or plan.remote
                push(plan)
            end } },
            first = 1,
        }
    end, function(text) say(tostring(text)) end)
end

--- Undoes a merge that isn't committed, if that is meant.
function M.abortMerge()
    if work.isTaken() or not repo.isMerging() then return end
    question.ask {
        title = "Abort the merge?",
        text = "Its files go back to how they were before it. What you changed, resolved or staged in them since then "
            .. "is lost. Your commits stay.",
        answers = { { text = "Abort the merge", run = function()
            work.run {
                doing = "Aborting the merge", ask = function() return git:abortMerge() end,
                done = function() snackbar "The merge was aborted" end, failed = failed "Git couldn't abort the merge",
            }
        end } },
    }
end

return M
