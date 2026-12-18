-- The line at the bottom: how far a remote is, or what is waited for before the app quits; then the keys that work now,
-- as many as fit (lib/keys.lua's and a box's hints, in lib/line.lua's order). A press on one does what the key does.
local look = require "lib.look"
local quitting = require "lib.quitting"
local remote = require "lib.remote"
local work = require "lib.work"

local function news()
    if quitting.isWaiting() then return ("Quitting after this: %s..."):format(work.doing()) end
    return remote.news()
end

return Row {
    spacing = 0, height = look.ROW,
    Text { text = function() return news() ~= "" and (" %s "):format(news()) or "" end, color = "warning" },
    KeyHints { width = "fill" },
}
