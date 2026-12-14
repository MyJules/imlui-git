-- The line at the bottom: how far a remote is, and the keys that work now, as many as fit. A press on one does what the
-- key does.
local cells = require "lib.cells"
local keys = require "lib.keys"
local look = require "lib.look"
local remote = require "lib.remote"

local function fitting()
    local news = remote.news()
    local out, used = {}, 1 + (news ~= "" and cells.width(news) + 2 or 0)
    for _, hint in ipairs(keys.hints()) do
        local width = cells.width(hint.key) + cells.width(hint.what) + 3
        if used + width <= look.columns() then
            used = used + width
            out[#out + 1] = hint
        end
    end
    return out
end

return Row { spacing = 0, height = 16, Text { text = function()
    local news = remote.news()
    return news ~= "" and " " .. news .. " " or ""
end, color = look.tag }, Repeater { model = fitting, delegate = function(hint)
    return Text {
        spans = { { " " .. hint.key .. " ", color = "primary" }, { hint.what .. " ", color = "onSurfaceVariant" } },
        onPressedChanged = function(_, pressed) if pressed and hint.run then hint.run() end end,
    }
end } }
