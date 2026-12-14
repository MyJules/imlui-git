-- The line at the bottom: how far a remote is, or what is waited for before the app quits; then the keys that work now,
-- as many as fit. A press on one does what the key does.
local cells = require "lib.cells"
local hints = require "lib.hints"
local look = require "lib.look"
local quitting = require "lib.quitting"
local remote = require "lib.remote"
local work = require "lib.work"

local function news()
    if quitting.isWaiting() then return ("Quitting after this: %s..."):format(work.doing()) end
    return remote.news()
end

local function fitting()
    local first = news()
    local out, used = {}, 1 + (first ~= "" and cells.width(first) + 2 or 0)
    for _, hint in ipairs(hints.now()) do
        local width = cells.width(hint.key) + cells.width(hint.what) + 3
        if used + width <= look.columns() then
            used = used + width
            out[#out + 1] = hint
        end
    end
    return out
end

return Row {
    spacing = 0, height = look.ROW,
    Text { text = function() return news() ~= "" and (" %s "):format(news()) or "" end, color = look.tag },
    Repeater {
        model = fitting,
        delegate = function(hint)
            return Text {
                spans = { { " " .. hint.key .. " ", color = "primary" },
                          { hint.what .. " ", color = "onSurfaceVariant" } },
                onPressedChanged = function(_, pressed) if pressed and hint.run then hint.run() end end,
            }
        end,
    },
}
