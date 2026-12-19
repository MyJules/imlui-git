-- Fetching, pulling and pushing.
local format = require "lib.format"
local joining = require "lib.joining"
local question = require "lib.question"
local repo = require "lib.repo"
local tell = require "lib.tell"
local work = require "lib.work"

local M = {}

--- What is awaited and how far it is, "" for nothing.
function M.news()
    if not work.isTalking() then return "" end
    return git.progress ~= "" and ("%s: %s"):format(work.doing(), git.progress) or work.doing() .. "..."
end

-- What can be done now, as the keys' line says it.
function M.canFetch() return repo.info.value ~= nil and #repo.info.value.remotes > 0 end
function M.canPull()
    local info = repo.info.value
    return M.canFetch() and info.branch ~= "" and info.upstream ~= "" and not info.upstreamGone and not info.merging
end
function M.canPush()
    local info = repo.info.value
    return M.canFetch() and info.branch ~= "" and info.head ~= ""
end

local function noRemote()
    if not repo.info.value or M.canFetch() then return false end
    tell.why "There is no remote: `git remote add` names one"
    return true
end

function M.fetch()
    if noRemote() then return end
    work.start {
        doing = "Fetching", talks = true, ask = function() return git:fetch(true) end,
        done = function() snackbar "Fetched" end, failed = tell.failure "Git couldn't fetch",
    }
end

-- What came of bringing in the upstream's commits into `checkout`: the branch and its commit, which a question is about.
local integrate
local function integrated(result, checkout)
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
    elseif result.result == "conflicts" or result.result == "rebaseConflicts" then
        joining.showConflicts(result)
    else
        if not question.canAsk() then
            return tell.why(("%s and %s went apart: p asks how to join them"):format(repo.head(), upstream))
        end
        local function by(way) return function() integrate(way, checkout) end end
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

function integrate(way, checkout)
    work.start {
        doing = way == "rebase" and "Rebasing" or "Merging", movesHead = true,
        ask = function() return git:integrate(way, checkout) end,
        done = function(result) integrated(result, checkout) end,
        failed = tell.failure(way == "rebase" and "Git couldn't rebase" or "Git couldn't merge"),
    }
end

function M.pull()
    if repo.isTaken() or noRemote() then return end
    local info = repo.info.value
    if not info then return end
    local unfinished = repo.unfinished()
    if unfinished then return tell.why(unfinished) end
    if info.branch == "" then return tell.why "HEAD is on no branch, so there is nothing to pull into" end
    if info.upstream == "" then return tell.why(info.branch .. " has no upstream to pull from: P publishes it") end
    if info.upstreamGone then
        return tell.why(("%s is gone, so there is nothing to pull: P pushes %s there again"):format(info.upstream,
            info.branch))
    end
    local checkout = { branch = info.branch, id = info.head }
    work.run {
        doing = "Pulling", talks = true, movesHead = true,
        ask = async(function()
            await(git:fetch(false))
            work.endTalk()
            return await(git:integrate("ask", checkout))
        end),
        done = function(result) integrated(result, checkout) end,
        failed = tell.failure "Git couldn't pull",
    }
end

-- What pushes as `plan` says, for lib/work.lua.
local function pushing(plan)
    local target = plan.remote .. "/" .. plan.target
    return {
        doing = "Pushing", talks = true, ask = function() return git:push(plan) end,
        done = function() snackbar("Pushed to " .. target) end, failed = tell.failure "Git couldn't push",
    }
end

-- What a push would do to a remote's branch that has commits this one lacks.
local function replacing(plan, target)
    local one, none = plan.replaced == 1, plan.commits == 0
    local up = none and "No new commits go"
        or format.count(plan.commits, "commit") .. (plan.commits == 1 and " goes" or " go")
    local text = ("%s up, and %d on the remote %s %s."):format(up, plan.replaced, one and "is" or "are",
        none and "deleted" or "replaced")
    if plan.foreign == 0 then
        text = text .. "\n\n"
        if none then return text .. (one and "It was" or "They were") .. " in this branch before." end
        return text .. (one and "That is the old version" or "Those are the old versions")
            .. ", from before an amend or a rebase."
    end
    local who = plan.foreign < plan.replaced
        and ("%d of them %s"):format(plan.foreign, plan.foreign == 1 and "was" or "were")
        or one and "It was" or "They were"
    local them = plan.foreign == 1 and "it" or "them"
    text = text .. ("\n\n%s never in this branch, so somebody else may have made %s. A force push deletes %s there")
        :format(who, them, them)
    -- A pull is from the upstream, which may be another branch than the one a push goes to.
    return text .. (repo.info.value.upstream == target and ("; p pulls %s instead."):format(them) or ".")
end

--- Says what would go where, and pushes it once that is confirmed.
function M.push()
    if repo.isTaken() or noRemote() then return end
    question.after(git:pushPlan(), nil, function(plan)
        local count, target = format.count(plan.commits, "commit"), plan.remote .. "/" .. plan.target
        if not plan.publish then
            if plan.isNew then -- pushed to another remote than its upstream's, which stays
                return question.confirm {
                    title = "Push", text = ("It isn't on %s yet: %s to %s."):format(plan.remote,
                        plan.commits > 0 and count or "its name goes, without new commits,", target),
                    answer = "Push", byEnter = true, job = pushing(plan),
                }
            end
            if plan.commits == 0 and plan.foreign > 0 then -- just behind: there is nothing to push
                return tell.why(("%s has everything already, and %s more"):format(target,
                    format.count(plan.replaced, "commit")))
            end
            if plan.replaced > 0 then
                return question.confirm {
                    title = ("Replace %s?"):format(target), text = replacing(plan, target),
                    answer = "Force push", job = pushing(plan),
                }
            end
            if plan.commits == 0 then return tell.why(target .. " has everything already") end
            return question.confirm {
                title = "Push", text = ("%s to %s"):format(count, target),
                answer = "Push", byEnter = true, job = pushing(plan),
            }
        end
        local several, chosen = #plan.remotes > 1, 1
        for i, name in ipairs(plan.remotes) do if name == plan.remote then chosen = i end end
        question.ask {
            title = "Publish " .. plan.branch,
            text = several and "It isn't on a remote yet. Publish it under the same name to:"
                or ("It isn't on a remote yet: %s to %s%s."):format(
                    plan.commits > 0 and count or "its name goes, without new commits,", target,
                    plan.followsLocal and "" or ", which will be its upstream"),
            choices = several and plan.remotes or nil, chosen = chosen,
            answers = { { text = "Publish", run = function(remote)
                plan.remote = remote or plan.remote
                work.start(pushing(plan))
            end } },
            first = 1,
        }
    end)
end

return M
