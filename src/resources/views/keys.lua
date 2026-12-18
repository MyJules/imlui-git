-- Keys as Shortcuts, in the window: lib/keys.lua's, or those of the list of repositories. A box over it has the keys,
-- but for those that work in a box too: the others rest from the moment it opens, before it shows.
local box = require "lib.box"
local line = require "lib.line"

local function enabled(key)
    if key.inBoxes then return key.when end
    local when = key.when or function() return true end
    return function() return not box.isAnyOpen() and when() end
end

local function shortcut(key)
    local run = key.run
    return Shortcut {
        keys = { table.unpack(key) },
        onActivated = run and function() run() end, -- without it only a hint
        enabled = enabled(key),
        scope = key.inBoxes and "app" or "layer",
        hint = key.hint,
        priority = key.line and line.priority(key.line),
        description = key.description,
    }
end

---@param all Key[]
return function(all) return Repeater { model = all, delegate = shortcut } end
