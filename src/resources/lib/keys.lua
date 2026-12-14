-- Every key of the app: what it does, when, and what the line at the bottom says of it.
local actions = require "lib.actions"
local app = require "lib.app"
local changes = require "lib.changes"
local commits = require "lib.commits"
local look = require "lib.look"

local s = app.state
local SIDEWAYS = 8 -- columns

local function notTyping() return not s.searching end
local function inDiff() return actions.diff() ~= nil and notTyping() end
local function move(by) return function() actions.cursor().move(by) end end
local function page(by) return function() actions.cursor().page(by) end end

-- keys: chords for shortcut(); run; when: whether they work now (always without one).
local KEYS = {
    { { "UpArrow", "K" }, move(-1), notTyping },
    { { "DownArrow", "J" }, move(1), notTyping },
    { { "PageUp" }, page(-1) },
    { { "PageDown" }, page(1) },
    { { "Home" }, function() actions.cursor().first() end, notTyping },
    { { "End" }, function() actions.cursor().last() end, notTyping },
    { { "LeftArrow", "H" }, function() actions.sideways(-SIDEWAYS) end, inDiff },
    { { "RightArrow", "L" }, function() actions.sideways(SIDEWAYS) end, inDiff },
    { { "Enter", "KeypadEnter" }, actions.open },
    { { "Escape" }, actions.back },
    { { "Tab" }, function() actions.nextPart(1) end, notTyping },
    { { "Shift+Tab" }, function() actions.nextPart(-1) end, notTyping },
    { { "Slash" }, actions.search, notTyping },
    { { "F2" }, function() app.show("commits") end },
    { { "F3" }, changes.show },
    { { "F4" }, function() app.show("branches") end },
    { { "F5" }, actions.reload },
    { { "F6" }, look.switchTheme },
    { { "Ctrl+Q" }, quit },
}

local M = {}

function M.bind()
    for _, key in ipairs(KEYS) do
        local chords, run, when = table.unpack(key)
        for _, chord in ipairs(chords) do
            shortcut(chord, function() if not when or when() then run() end end)
        end
    end
end

--- The keys worth saying now, the most useful ones first: { key, what }.
function M.hints()
    if s.searching then
        return { { "Enter", "to the list" }, { "Esc", "end search" }, { "\u{2191}\u{2193}", "move" }, { "Ctrl+Q", "quit" } }
    end
    local out = { { "\u{2191}\u{2193}", inDiff() and "scroll" or "move" } }
    local function add(key, what) if what then out[#out + 1] = { key, what } end end
    add("Enter", actions.enterHint())
    add("Esc", actions.backTo())
    add("Ctrl+Q", "quit")
    add("\u{2190}\u{2192}", inDiff() and "sideways" or nil)
    add("/", s.view == "commits" and "search" or nil)
    add("Tab", #app.PARTS[s.view] > 1 and "next part" or nil)
    add("F5", "reload")
    add("F6", look.columns() >= 100 and "light or dark" or nil)
    return out
end

return M
