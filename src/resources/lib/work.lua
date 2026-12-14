-- What changes the repository: one after the other, in the order it was asked for. Then all that shows is read again.
local loader = require "lib.loader"

local s = state { doing = "", talking = false } -- what is being done, "" for nothing; whether a remote is awaited
local queue, current = {}, nil
local M = { state = s }

-- Forgets what waits behind job `job`, which didn't come to its end: it was meant for a repository in which that had
-- worked. `why`: "failed".
local function drop(job, why)
    local waiting = table.move(queue, 2, #queue, 1, {})
    queue = {}
    return function()
        for _, waits in ipairs(waiting) do
            if waits.dropped then waits.dropped(("Not done, as what came before it %s: %s"):format(why, job.doing)) end
        end
    end
end

local function step()
    local job = queue[1]
    s.doing, s.talking = job and job.doing or "", job and job.talks or false
    if not job then return loader.reloadAll() end
    current = job.ask()
    current:next(function(value)
        table.remove(queue, 1)
        if job.done then job.done(value) end
        step()
    end, function(problem)
        local tell = drop(job, "failed")
        job.failed(tostring(problem))
        tell()
        step()
    end)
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
    local tell = drop(queue[1], "was stopped")
    current:cancel()
    step()
    tell()
    snackbar(what .. " was stopped")
end

--- Whether nothing new may start now, which is said then: what a remote brings may still have to be asked about.
function M.isTaken()
    if not queue[1] or not queue[1].talks then return false end
    snackbar(("%s: wait for it%s"):format(s.doing, s.talking and ", or stop it with Esc" or ""))
    return true
end

--- job.doing: what it is; job.talks: whether it begins with a remote; job.ask(): its future; job.done(value),
--- job.failed(message); job.dropped(message): it isn't done, as one before it failed, for one that has to know.
function M.run(job)
    queue[#queue + 1] = job
    if #queue == 1 then step() end
end

return M
