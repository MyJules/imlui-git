-- The Dialog of the box `name` (lib/box.lua). `props`: a Dialog's.
local box = require "lib.box"
local look = require "lib.look"

return function(name, props)
    props.width = function() return look.boxColumns() * look.COLUMN end
    props.open = function() return box.isOpen(name) end
    props.onClosed = function() box.close(name) end
    return Dialog(props)
end
