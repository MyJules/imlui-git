-- The line at the bottom: the keys that work now, as many as fit. A press on one does what the key does.
local cells = require "lib.cells"
local keys = require "lib.keys"
local look = require "lib.look"

local function fitting()
    local out, used = {}, 1
    for _, hint in ipairs(keys.hints()) do
        local width = cells.width(hint.key) + cells.width(hint.what) + 3
        if used + width <= look.columns() then
            used = used + width
            out[#out + 1] = hint
        end
    end
    return out
end

return Row { spacing = 0, height = 16, Repeater { model = fitting, delegate = function(hint)
    return Text {
        spans = { { " " .. hint.key .. " ", color = "primary" }, { hint.what .. " ", color = "onSurfaceVariant" } },
        onPressedChanged = function(_, pressed) if pressed and hint.run then hint.run() end end,
    }
end } }
