-- The line at the bottom: the keys that work now, as many as fit.
local cells = require "lib.cells"
local keys = require "lib.keys"
local look = require "lib.look"

return Text { width = "fill", spans = function()
    local spans, used = {}, 1
    for _, hint in ipairs(keys.hints()) do
        local key, what = table.unpack(hint)
        local width = cells.width(key) + cells.width(what) + 3
        if used + width > look.columns() then break end
        used = used + width
        spans[#spans + 1] = { " " .. key .. " ", color = "primary" }
        spans[#spans + 1] = { what .. " ", color = "onSurfaceVariant" }
    end
    return spans
end }
