-- What changes the repository: one after the other, in the order it was asked for. Then all that shows is read again.
local loader = require "lib.loader"

local s = state { doing = "" } -- what is being done, "" for nothing
local queue = {}
local M = {}

local function step()
    local job = queue[1]
    s.doing = job and job.doing or ""
    if not job then return loader.reloadAll() end
    job.ask():next(function(value)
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

--- job.doing: what it is; job.ask(): its future; job.done(value), job.failed(message).
function M.run(job)
    queue[#queue + 1] = job
    if #queue == 1 then step() end
end

return M
