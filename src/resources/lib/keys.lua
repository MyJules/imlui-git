-- Every key of the app: what it does, when, and what the line at the bottom says of it.
local actions = require "lib.actions"
local app = require "lib.app"
local changes = require "lib.changes"
local commits = require "lib.commits"
local long_text = require "views.long_text"
local look = require "lib.look"
local staging = require "lib.staging"
local writing = require "lib.writing"

local s = app.state
local SIDEWAYS = 8 -- columns

local function notTyping() return not s.searching end
local function inDiff() return actions.diff() ~= nil and notTyping() end
local function move(by) return function() actions.cursor().move(by) end end
local function page(by) return function() actions.cursor().page(by) end end
local function inChanges() return s.view == "changes" and notTyping() end

-- chords for shortcut(); run; when: whether they work now (always without one).
local KEYS = {
    { { "UpArrow", "K" }, move(-1), notTyping },
    { { "DownArrow", "J" }, move(1), notTyping },
    { { "PageUp" }, page(-1) },
    { { "PageDown" }, page(1) },
    { { "Space" }, staging.toggle, inChanges },
    { { "A" }, staging.toggleAll, inChanges },
    { { "C" }, writing.open, inChanges },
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
}
-- These work in a box too.
local ALWAYS = {
    { { "F6" }, look.switchTheme },
    { { "Ctrl+Q" }, quit },
    { { "PageUp" }, function() long_text.page(-1) end },
    { { "PageDown" }, function() long_text.page(1) end },
}

local M = {}

-- Returns what takes them away again.
local function bindAll(keys)
    local stops = {}
    for _, key in ipairs(keys) do
        local chords, run, when = table.unpack(key)
        for _, chord in ipairs(chords) do
            stops[#stops + 1] = shortcut(chord, function() if not when or when() then run() end end)
        end
    end
    return function()
        for _, stop in ipairs(stops) do stop() end
    end
end

function M.bind()
    bindAll(ALWAYS)
    local unbind = bindAll(KEYS)
    -- A box has the keys for itself: what is typed in it is no command, and Tab moves in it.
    watch(s, "box", function(box)
        unbind()
        unbind = box == "" and bindAll(KEYS) or function() end
    end)
end

--- The keys worth saying now, the most useful ones first: { key, what, run }s.
function M.hints()
    local out = {}
    local function add(key, what, run) if what then out[#out + 1] = { key = key, what = what, run = run } end end
    if s.box ~= "" then
        add("Enter", s.box == "commit" and "commit" or nil)
        add("Tab", s.box == "commit" and "next field" or nil)
        add("Esc", "close")
        add("Ctrl+Q", "quit", quit)
        return out
    end
    if s.searching then
        add("Enter", "to the list", actions.open)
        add("Esc", "end search", actions.back)
        add("\u{2191}\u{2193}", "move")
        add("Ctrl+Q", "quit", quit)
        return out
    end
    add("\u{2191}\u{2193}", inDiff() and "scroll" or "move")
    if inChanges() then
        add("Space", staging.verb(), staging.toggle)
        add("C", not writing.obstacle() and "commit" or nil, writing.open)
    end
    local ownFirst = inChanges() and look.columns() < 64 -- else what is special here wouldn't fit
    if ownFirst then add("Ctrl+Q", "quit", quit) end
    add("Enter", actions.enterHint(), actions.open)
    add("Esc", actions.backTo(), actions.back)
    if not ownFirst then add("Ctrl+Q", "quit", quit) end
    add("A", inChanges() and staging.allVerb() or nil, staging.toggleAll)
    add("\u{2190}\u{2192}", inDiff() and "sideways" or nil)
    add("/", s.view == "commits" and "search" or nil, actions.search)
    add("Tab", #app.PARTS[s.view] > 1 and "next part" or nil, function() actions.nextPart(1) end)
    add("F5", "reload", actions.reload)
    add("F6", look.columns() >= 100 and "light or dark" or nil, look.switchTheme)
    return out
end

return M
