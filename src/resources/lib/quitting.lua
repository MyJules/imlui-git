-- Quitting. The changes that were asked for are made first: those that still wait for their turn would be lost. When
-- the app quits at once they are named in the terminal.
local work = require "lib.work"

local s = state { waiting = false }
local M = {}

--- Quits once the changes are made, or at once when it is asked for again. A fetch or a push isn't waited for. When a
--- change fails the app stays, as its message would be lost.
function M.start()
    work.forgetRemotes()
    if s.waiting or work.doing() == "" or work.isTalking() then
        work.leaveUndone()
        return quit()
    end
    s.waiting = true
    work.whenDone(function() quit() end, function() s.waiting = false end)
end

function M.isWaiting() return s.waiting end

return M
