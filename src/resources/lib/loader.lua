-- A value of git's that follows what the app shows: asked for again when `key()` changes, the request before it
-- cancelled, so an old answer never replaces a newer one. The old value stays until there is a new one, or until that
-- takes noticeable time.
local session = require "lib.session"

local NOTICEABLE = 250 -- ms

local all = {}
local M = {}

---@class LoaderOptions
---@field key fun(): string?  what the value is for; nil: none is needed
---@field ask fun(again: boolean): any  the future of a value; `again`: the key is the same as before
---@field done? fun(value: any, again: boolean, old: any)  the value is there; `old`: the one before
---@field wait? fun(): number  ms that a new key has to last, for one that may change quickly

---@class Loader
---@field value any  nil until the first one is there
---@field key string?  what is needed now
---@field valueKey string?  what `value` is for
---@field error string?  why there is no newer value
---@field pending boolean  one is being asked for
---@field slow boolean  that takes noticeable time
---@field stale boolean?  set it to have the value read again
---@field update fun()
---@field shows fun(): boolean

---@param o LoaderOptions
---@return Loader
function M.new(o)
    local l = { pending = false, slow = false }
    local future, waiting, noticing
    local outdated = false -- the value was to be read again, and wasn't yet: its key may have gone and come back

    local function stop()
        clearTimer(waiting)
        clearTimer(noticing)
        if future then future:cancel() end
        future, waiting, noticing = nil, nil, nil
        l.slow, l.pending = false, false
    end

    local function ask()
        waiting = nil
        if o.key() ~= l.key then -- not needed any more
            l.key = nil
            return stop()
        end
        local key, again = l.key, l.valueKey == l.key
        local asked = o.ask(again)
        future = asked
        local function settle(problem)
            future = nil
            stop()
            l.error = problem
        end
        asked:next(function(value)
            if future ~= asked then return end
            settle(nil)
            local old = l.value
            l.value, l.valueKey, outdated = value, key, false
            if o.done then o.done(value, again, old) end
        end, function(problem)
            if future == asked then settle(tostring(problem)) end
        end)
    end

    --- Asks when there is something to ask: every frame.
    function l.update()
        local key = o.key()
        if key == nil or key == l.key and not l.stale then return end
        local changed = key ~= l.key
        stop()
        if changed then l.error = nil end
        l.key, outdated, l.stale = key, outdated or l.stale, false
        if key == l.valueKey and not outdated then return end -- back before the other one came
        l.pending = true
        local wait = changed and o.wait and o.wait() or 0
        noticing = setTimeout(function() l.slow = true end, wait + NOTICEABLE)
        if wait > 0 then waiting = setTimeout(ask, wait) else ask() end
    end

    --- Whether `value` can show: the one asked for, or for a moment the one before it.
    function l.shows() return l.value ~= nil and (l.valueKey == l.key or l.pending and not l.slow) end

    all[#all + 1] = l
    session.whileOpen(stop)
    return l
end

function M.updateAll()
    for _, l in ipairs(all) do l.update() end
end

--- Asks for everything again; what doesn't show now, when it does.
function M.reloadAll()
    for _, l in ipairs(all) do l.stale = true end
end

return M
