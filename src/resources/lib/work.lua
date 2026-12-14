-- What changes the repository: one after the other, in the order it was asked for. Then all that shows is read again.
local loader = require "lib.loader"

local s = state { doing = "", talking = false } -- what is being done, "" for nothing; whether a remote is awaited
local queue, current = {}, nil
local M = { state = s }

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
        queue = {} -- what waited was meant for a repository in which this had worked
        job.failed(tostring(problem))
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
    queue = {}
    current:cancel()
    step()
    snackbar(what .. " was stopped")
end

--- Whether nothing new may start now, which is said then: what a remote brings may still have to be asked about.
function M.isTaken()
    if not queue[1] or not queue[1].talks then return false end
    snackbar(("%s: wait for it%s"):format(s.doing, s.talking and ", or stop it with Esc" or ""))
    return true
end

--- job.doing: what it is; job.talks: whether it begins with a remote; job.ask(): its future; job.done(value),
--- job.failed(message).
function M.run(job)
    queue[#queue + 1] = job
    if #queue == 1 then step() end
end

return M
