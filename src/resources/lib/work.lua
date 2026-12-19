-- What changes the repository: one after the other, in the order it was asked for. Then all that shows is read again.
local box = require "lib.box"
local loader = require "lib.loader"

---@class Job
---@field doing string  what it is: "Staging"
---@field ask fun(): any  does it, and returns its future
---@field done? fun(value: any)
---@field failed fun(message: string)
---@field dropped? fun(message: string)  it isn't done, as one before it failed. Without this that one's message says so
---@field talks? boolean  it begins with a remote
---@field movesHead? boolean  HEAD may be another commit or branch after it
---@field once? string  a name for what can't be done twice: a second one isn't taken while the first one waits
---@field text? string  what the user wrote for it, as a commit's message: said in the terminal if it is never done

local s = state { doing = "", talking = false } -- what is being done, "" for nothing; whether a remote is awaited
local queue = {} ---@type Job[] the first one is at work
local current -- its future
local moved -- what moved HEAD, "Switching", until HEAD is read again; nil for nothing
local done, failed -- whenDone()'s
local M = { state = s }

local step

-- Ends the job at work: `tell(...)` says what came of it, then the next one begins.
local function finish(tell, ...)
    local told, mistake = xpcall(tell, debug.traceback, ...)
    local job = table.remove(queue, 1) -- only now: a job that `tell` asks for waits its turn
    if job.movesHead then moved = job.doing end
    step()
    if not told then error(mistake, 0) end -- it is reported, and the other jobs go on
end

-- What waits behind the job at work isn't done when that one fails or is stopped: it was meant for a repository in
-- which that had worked. Takes those jobs out of the queue. Returns what to add to the message about the job at work,
-- and a function that calls the `dropped` of those that have one. `why`: "failed".
local function drop(why)
    local job = queue[1]
    local waiting = table.move(queue, 2, #queue, 1, {})
    queue = { job }
    local others = {}
    for _, waits in ipairs(waiting) do
        if not waits.dropped then others[#others + 1] = waits.doing end
    end
    local function tell()
        for _, waits in ipairs(waiting) do
            if waits.dropped then waits.dropped(("Not done, as what came before it %s: %s"):format(why, job.doing)) end
        end
    end
    return #others > 0 and "\n\nSo this wasn't done either: " .. table.concat(others, ", ") .. "." or "", tell
end

function step()
    local job = queue[1]
    s.doing, s.talking = job and job.doing or "", job and job.talks or false
    if not job then
        loader.reloadAll()
        local tell = done
        done, failed = nil, nil
        return tell and tell()
    end
    current = job.ask()
    current:next(function(value)
        finish(job.done or function() end, value)
    end, function(problem)
        finish(function()
            local more, tellOthers = drop "failed"
            job.failed(tostring(problem) .. more)
            tellOthers()
            local tell = failed
            done, failed = nil, nil
            if tell then tell() end
        end)
    end)
end

--- Calls whenDone() once every change is made, or whenFailed() as soon as one fails.
function M.whenDone(whenDone, whenFailed) done, failed = whenDone, whenFailed end

--- For a job whose outcome has to be read, as conflicts: what waits for the changes to be made, the quit, is told
--- that one failed.
function M.stay()
    local tell = failed
    done, failed = nil, nil
    if tell then tell() end
end

local begun = 0
--- How many jobs were asked for so far: another number once something was done meanwhile.
function M.begun() return begun end

--- For a quit that doesn't wait: the jobs that wait for their turn are handed to `git`, which says in the terminal,
--- once the app has ended, that they weren't done. The one at work is git's already. Those handed over are git's then,
--- so a second quit hands nothing again.
function M.leaveUndone()
    for i = 2, #queue do git:leaveUndone(queue[i].doing, queue[i].text or "") end
    for i = #queue, 2, -1 do queue[i] = nil end
end

--- Leaves out the fetches and pushes that haven't begun.
function M.forgetRemotes()
    for i = #queue, 2, -1 do
        if queue[i].talks then table.remove(queue, i) end
    end
end

--- What is being done: "Staging", "" for nothing.
function M.doing() return s.doing end

--- Whether a remote is awaited, which may take long: stop() ends it.
function M.isTalking() return s.talking end
--- The remote has answered: what follows isn't to be stopped.
function M.endTalk() s.talking = false end

function M.stop()
    if not s.talking then return end
    local what = s.doing
    current:cancel()
    finish(function()
        local more, tellOthers = drop "was stopped"
        tellOthers()
        snackbar(what .. " was stopped" .. more)
    end)
end

--- Whether nothing new may start now, which is said then: what a remote brings may still have to be asked about.
function M.isTaken()
    for _, job in ipairs(queue) do
        if job.talks then
            -- In a box Esc closes the box.
            local stops = s.talking and not box.isAnyOpen()
            snackbar(("%s: wait for it%s"):format(job.doing, stops and ", or stop it with Esc" or ""))
            return true
        end
    end
    return false
end

--- What moves HEAD or has just moved it, "Switching"; nil for nothing.
function M.headMover()
    for _, job in ipairs(queue) do
        if job.movesHead then return job.doing end
    end
    return moved
end
--- HEAD was read again.
function M.headIsRead() moved = nil end

--- Does `job` once those before it are done.
---@param job Job
function M.run(job)
    for _, other in ipairs(queue) do
        if job.once and other.once == job.once then return end
    end
    queue[#queue + 1] = job
    begun = begun + 1
    if #queue == 1 then step() end
end

--- The same, unless nothing new may start now.
---@param job Job
function M.start(job)
    if not M.isTaken() then M.run(job) end
end

return M
