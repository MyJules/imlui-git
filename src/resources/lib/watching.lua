-- What is changed elsewhere, in an editor or another terminal, shows by itself: git:signs() is asked now and then, and
-- what its answer says is others is read again.
local app = require "lib.app"
local box = require "lib.box"
local changes = require "lib.changes"
local loader = require "lib.loader"
local session = require "lib.session"
local work = require "lib.work"

local EVERY = 2000 -- ms from an answer to the next question
local SHARE = 10   -- times what the answer took, if that is longer: a slow repository isn't kept busy

local s = app.state
local M = {}

local known           -- the last signs; {} after a failure, so that what failed with them is read again
local asking, waiting -- the future, or the timer for the next one; none of them: it is asked when the box closes
local own = false     -- whether the app made a change after `known`, and has read all again

-- What is asked in these boxes is about what shows under them.
local function inQuestion() return box.isOpen "question" or box.isOpen "branch" end

local function compare(signs)
    if not known or own then
        known, own = signs, false
        return
    end
    local before = known
    known = signs
    if signs.history ~= before.history then
        loader.reloadAll()
    elseif signs.files ~= before.files then
        changes.status.stale, changes.diff.stale = true, true
    end
end

local function ask()
    local began, asked = ui.time(), git:signs()
    asking = asked
    local function goOn()
        asking = nil
        waiting = setTimeout(function()
            waiting = nil
            if not inQuestion() then ask() end
        end, math.max(EVERY, (ui.time() - began) * 1000 * SHARE))
    end
    asked:next(function(signs)
        if asking ~= asked then return end
        if inQuestion() and not own then
            asking = nil
            return
        end
        compare(signs)
        goOn()
    end, function() -- as while the folder is away for a moment
        if asking ~= asked then return end
        known, own = {}, false
        goOn()
    end)
end

function M.start()
    ask()
    session.whileOpen(function()
        clearTimer(waiting)
        if asking then asking:cancel() end
        asking, waiting = nil, nil
    end)
    session.whileOpen(watch(work.state, "doing", function(doing)
        if doing == "" then return ask() end -- all is read again now: what the signs are with it
        own = true
        clearTimer(waiting)
        if asking then asking:cancel() end
        asking, waiting = nil, nil
    end))
    session.whileOpen(watch(s, "box", function()
        if not inQuestion() and work.doing() == "" and not asking and not waiting then ask() end
    end))
end

return M
