-- The Dialog of the box `name` (lib/box.lua). `props`: a Dialog's. Over the window it has the keys: those of the window
-- rest, but for the ones that work in a box too (lib/keys.lua).
local box = require "lib.box"
local line = require "lib.line"
local look = require "lib.look"

return function(name, props)
    props.width = function() return look.boxColumns() * look.COLUMN end
    props.open = function() return box.isOpen(name) end
    props.onOpenChanged = function(_, open) if not open then box.close(name) end end
    table.insert(props, 1, Shortcut { "Escape", hint = "close", priority = line.priority "back" }) -- the Dialog's own
    return Dialog(props)
end
