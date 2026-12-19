-- A folder's repositories (the `repos` global, src/git/workspace.cppm): what their list shows, and fetching, pulling
-- and pushing all of them. It goes on while a repository is open.
local session = require "lib.session"

local EVERY = 3000 -- ms at least from the end of one look at what has changed in them to the next
local SHARE = 5    -- times what the last look took, if that is longer: many repositories don't keep git busy

local s = state { hiding = false } -- whether the list leaves out those with nothing to do
-- The list's current line, and the place in the list of all of the repository that was chosen for it: the line follows
-- that one when lines come and go, or goes to the next one that shows.
local M = { index = 1, chosen = 1, state = s }

--- Whether nothing in it waits for the user, nor did anything that was done to all of them go wrong in it.
function M.isQuiet(line)
    local unpublished = line.remote and line.branch ~= "" and line.upstream == ""
    return line.known and line.problem == "" and line.changed == 0 and line.ahead == 0 and line.behind == 0
        and line.waits == "" and not line.upstreamGone and not unpublished and line.doing == ""
        and line.outcome ~= "left" and line.outcome ~= "failed"
end

local all, shown, files, seen, seenHiding, seenChosen = {}, {}, {}, -1, false, nil
local function fresh()
    local version, hiding = repos.version, s.hiding
    if version == seen and hiding == seenHiding and M.chosen == seenChosen then return end
    if version ~= seen then all, files = repos:lines(), {} end
    seen, seenHiding, seenChosen, shown = version, hiding, M.chosen, {}
    for place, line in ipairs(all) do
        line.place = place -- in the list of all, which repos:enter() and repos:files() count in
        if not hiding or not M.isQuiet(line) then shown[#shown + 1] = line end
    end
    M.index = #shown
    for i, line in ipairs(shown) do
        if line.place >= M.chosen then
            M.index = i
            break
        end
    end
    M.index = math.max(1, M.index)
end

--- The lines the list shows: those with nothing to do are left out while `state.hiding`.
---@return GitRepoLine[]
function M.lines()
    fresh()
    return shown
end

--- Every one's line, hidden or not.
function M.all()
    fresh()
    return all
end

--- How many lines are left out.
function M.hidden() return #M.all() - #M.lines() end

--- The changed files of the repository of `line`.
function M.files(line)
    fresh()
    files[line.place] = files[line.place] or repos:files(line.place)
    return files[line.place]
end

--- The current line's index in `lines()`.
function M.at()
    fresh()
    return M.index
end

--- Makes the line at `index` of `lines()` the current one.
function M.select(index)
    local line = M.lines()[index]
    M.index = index
    if line then M.chosen = line.place end
end

function M.current() return M.lines()[M.at()] end

local running -- the future of what is done to all of them, nil once it was stopped

--- What is done to all of them now: "Pulling", "" for nothing.
function M.doing() return repos.doing end

--- Whether it was stopped, and git hasn't ended yet.
function M.stopping() return repos.doing ~= "" and not running end

--- Whether Esc stops something.
function M.canStop() return running ~= nil end

-- The read under way; whether all of them are to be read once it is through, or what is done to all of them.
local reading, again
local timer, watching

local function later(took)
    clearTimer(timer)
    timer = nil
    if not watching then return end
    timer = setTimeout(function()
        timer = nil
        if repos.doing == "" then M.read(false) else later(0) end
    end, math.max(EVERY, took * SHARE))
end

--- Reads them again: all of them, or those in which something has changed. Never two reads at once, and none while
--- something is done to all of them: what it read of one could be stored after what that one came to.
function M.read(all)
    if reading or repos.doing ~= "" then
        again = again or all
        if not reading and not timer then later(0) end
        return
    end
    all, again = all or again, false
    local began, asked = ui.time(), repos:read(all or false)
    reading = asked
    local function done()
        if reading ~= asked then return end
        reading = nil
        if again and repos.doing == "" then return M.read(true) end
        later((ui.time() - began) * 1000)
    end
    asked:next(done, done)
end

--- Looks now and then at what has changed, until the returned function is called.
function M.watch()
    watching = true
    M.read(true)
    return function()
        watching = false
        clearTimer(timer)
        timer = nil
    end
end

local function isTaken()
    if repos.doing == "" then return false end
    if M.stopping() then
        snackbar "Stopping: wait for it"
    else
        snackbar(("%s: wait for it, or stop it with Esc"):format(repos.doing))
    end
    return true
end

-- The kinds of what came of each, in the order the summary counts them in.
local KINDS = { "moved forward", "up to date", "with new commits", "with nothing new", "with no upstream",
                "with upstream gone", "updated", "published", "went apart", "not fetched", "not pulled", "not pushed",
                "stopped", "failed" }

-- What came of `doing` with all of them: "Pulled: 2 moved forward, 5 up to date, 1 went apart, 1 failed". Those that
-- had nothing to do, as without a remote, aren't counted.
local function summary(done)
    local counts, order = {}, {}
    for _, kind in ipairs(KINDS) do order[#order + 1], counts[kind] = kind, 0 end
    for _, line in ipairs(M.all()) do
        if line.kind ~= "" then
            if not counts[line.kind] then order[#order + 1], counts[line.kind] = line.kind, 0 end
            counts[line.kind] = counts[line.kind] + 1
        end
    end
    local parts = {}
    for _, kind in ipairs(order) do
        if counts[kind] > 0 then parts[#parts + 1] = ("%d %s"):format(counts[kind], kind) end
    end
    if #parts == 0 then return done .. ": nothing to do" end
    return ("%s: %s"):format(done, table.concat(parts, ", "))
end

local function run(future, done)
    running = future
    -- A read under way may store what it read of one after what that one came to: all are read again at the end.
    if reading then again = true end
    future:next(function()
        if running == future then running = nil end
        if again then M.read(again) end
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
    if plan.publish then return ("%s: publish %s to %s, %s"):format(offer.name, plan.branch, target, commits) end
    -- To another remote than its upstream's, which hasn't the branch yet: its upstream stays.
    if plan.isNew then return ("%s: %s to %s, new there, %s"):format(offer.name, plan.branch, target, commits) end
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

--- Leaves out those with nothing to do, or shows them again. Returns the line of the current one then, or of the
--- next one that shows.
function M.toggleHiding()
    s.hiding = not s.hiding
    return M.at()
end

--- Opens the current one: in `view`, or in its changes when it has some.
function M.open(view)
    local line = M.current()
    if not line then return end
    session.show(line.place, view or (line.changed > 0 or line.waits ~= "") and "changes" or "commits")
end

-- Whether a change is made in the open one: it stays open meanwhile.
local function isBusy()
    local work = require "lib.work"
    if work.doing() == "" then return false end
    snackbar(work.doing() .. ": wait for it")
    return true
end

--- From a repository back to the list.
function M.back()
    if not isBusy() then session.show(nil) end
end

--- From a repository to the next one of the list (`by` 1), or the one before (-1), in the same `view`: of all of them,
--- as the header counts them, also those the list hides.
function M.step(by, view)
    if isBusy() then return end
    local place = repos.open + by
    if place < 1 or place > #M.all() then
        return snackbar(by > 0 and "This is the last repository" or "This is the first repository")
    end
    M.chosen = place
    session.show(place, view)
end

--- The place of the open one in the list of all, and how many there are: 2, 10.
function M.place() return repos.open, #M.all() end

return M
