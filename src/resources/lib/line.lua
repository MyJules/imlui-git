-- The order of the line at the bottom, the most useful keys first. A key names its place in it (`line` in
-- lib/keys.lua, and the boxes' keys), and its Shortcut's priority follows from that place.
local ORDER = {
    "now",       -- what can't wait: quit now; stop a fetch or a push
    "move",      -- the arrows
    "own",       -- the view's own keys: stage, commit, switch...
    "quitEarly", -- quit, where the screen is narrow
    "enter",
    "next",      -- Tab, in a box
    "back",      -- Esc
    "typed",     -- the arrows, while a search is typed
    "quit",
    "diff",      -- the keys of the diff in Changes
    "help",
    "stash",
    "changes",   -- the other keys of Changes
    "sideways",
    "pull",
    "push",
    "fetch",
    "search",
    "branch",    -- a new one
    "part",
    "reload",
    "theme",
}

local PRIORITY = {}
for i, name in ipairs(ORDER) do PRIORITY[name] = #ORDER - i end

local M = {}

--- A Shortcut's priority for the place `place`: one of the names above, or a function that returns one.
function M.priority(place)
    if type(place) == "function" then return function() return PRIORITY[place()] end end
    return assert(PRIORITY[place], place)
end

return M
