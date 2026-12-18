-- A folder's repositories (the `repos` global, src/git/workspace.cppm): what their list shows, and fetching, pulling
-- and pushing all of them. It goes on while a repository is open.
local session = require "lib.session"

local EVERY = 3000 -- ms between two looks at what has changed in them

local M = { index = 1 } -- the list's current line

local lines, files, seen = {}, {}, -1
local function fresh()
    if repos.version == seen then return end
    seen, lines, files = repos.version, repos:lines(), {}
end

---@return GitRepoLine[]
function M.lines()
    fresh()
    return lines
end

--- The changed files of the repository at `index`.
function M.files(index)
    fresh()
    files[index] = files[index] or repos:files(index)
    return files[index]
end

function M.current() return M.lines()[M.index] end

--- The branch most of them are on, nil when they are on as many others.
function M.usualBranch()
    local counts, most, usual = {}, 0, nil
    for _, line in ipairs(M.lines()) do
        if line.known and line.problem == "" and line.branch ~= "" then
            counts[line.branch] = (counts[line.branch] or 0) + 1
            if counts[line.branch] > most then most, usual = counts[line.branch], line.branch end
        end
    end
    return most > 1 and usual or nil
end

--- What is done to all of them now: "Pulling", "" for nothing.
function M.doing() return repos.doing end

local reading
--- Reads them again: all of them, or those in which something has changed.
function M.read(all)
    if reading and not all then return end
    local asked = repos:read(all or false)
    reading = asked
    local function done() if reading == asked then reading = nil end end
    asked:next(done, done)
end

local timer
--- Looks now and then at what has changed, until the returned function is called.
function M.watch()
    M.read(true)
    clearTimer(timer)
    timer = setInterval(function()
        if repos.doing == "" then M.read(false) end
    end, EVERY)
    return function()
        clearTimer(timer)
        timer = nil
    end
end

local function isTaken()
    if repos.doing == "" then return false end
    snackbar(("%s: wait for it, or stop it with Esc"):format(repos.doing))
    return true
end

-- What came of `doing` with all of them: "Pulled: 2 done, 1 left as it is, 1 failed".
local function summary(done)
    local counts = { done = 0, left = 0, failed = 0 }
    for _, line in ipairs(M.lines()) do
        if counts[line.outcome] then counts[line.outcome] = counts[line.outcome] + 1 end
    end
    local parts = { ("%d done"):format(counts.done) }
    if counts.left > 0 then parts[#parts + 1] = ("%d left as %s"):format(counts.left, counts.left == 1 and "it is" or "they are") end
    if counts.failed > 0 then parts[#parts + 1] = ("%d failed"):format(counts.failed) end
    return ("%s: %s"):format(done, table.concat(parts, ", "))
end

local running
local function run(future, done)
    running = future
    future:next(function()
        if running == future then running = nil end
        snackbar(summary(done), { duration = 6000 })
    end, function(problem)
        if running ~= future then return end -- stopped
        running = nil
        snackbar(tostring(problem), { duration = 8000 })
    end)
end

function M.fetch()
    if not isTaken() then run(repos:fetchAll(), "Fetched") end
end

function M.pull()
    if not isTaken() then run(repos:pullAll(), "Pulled") end
end

-- One line of the question for each offer: what goes where, or why it stays.
local function offered(offer)
    local plan = offer.plan
    local target = plan.remote .. "/" .. plan.target
    if offer.left ~= "" then return ("%s: not pushed, %s"):format(offer.name, offer.left) end
    local commits = ("%d commit%s"):format(plan.commits, plan.commits == 1 and "" or "s")
    if plan.publish then
        return ("%s: new branch %s to %s%s"):format(offer.name, plan.branch, target,
            plan.commits > 0 and ", " .. commits or "")
    end
    return ("%s: %s to %s"):format(offer.name, commits, target)
end

--- Says what would go where, and pushes it once that is confirmed.
function M.push()
    if isTaken() then return end
    repos:pushOffers():next(function(offers)
        if session.isInRepository() or repos.doing ~= "" then return end -- the user has gone on
        local question = require "lib.question"
        if not question.canAsk() then return end
        local texts, pushed = {}, 0
        for _, offer in ipairs(offers) do
            texts[#texts + 1] = offered(offer)
            if offer.left == "" then pushed = pushed + 1 end
        end
        if #offers == 0 then return snackbar "Nothing to push: the remotes have everything already" end
        if pushed == 0 then
            return require("lib.problem").show("Nothing can be pushed", table.concat(texts, "\n"))
        end
        question.ask {
            title = ("Push %d %s?"):format(pushed, pushed == 1 and "repository" or "repositories"),
            text = table.concat(texts, "\n"),
            answers = { { text = "Push", run = function()
                if not isTaken() then run(repos:pushAll(offers), "Pushed") end
            end } },
            first = 1,
        }
    end, function(problem) snackbar(tostring(problem), { duration = 8000 }) end)
end

--- Stops what is done to all of them. Returns whether there was something.
function M.stop()
    if not running then return false end
    local what = repos.doing
    running:cancel()
    running = nil
    snackbar(what .. " was stopped")
    return true
end

--- Opens the current one: in `view`, or in its changes when it has some.
function M.open(view)
    local line = M.current()
    if not line then return end
    session.show(M.index, view or (line.changed > 0 or line.waits ~= "") and "changes" or "commits")
end

--- From a repository back to the list.
function M.back()
    local work = require "lib.work"
    if work.doing() ~= "" then return snackbar(work.doing() .. ": wait for it") end
    session.show(nil)
end

return M
