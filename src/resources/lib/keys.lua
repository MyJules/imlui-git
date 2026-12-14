-- Every key of the app: what it does, when, and what the line at the bottom says of it.
local actions = require "lib.actions"
local app = require "lib.app"
local changes = require "lib.changes"
local commits = require "lib.commits"
local branches = require "lib.branches"
local long_text = require "views.long_text"
local look = require "lib.look"
local new_branch = require "lib.new_branch"
local remote = require "lib.remote"
local repo = require "lib.repo"
local staging = require "lib.staging"
local work = require "lib.work"
local writing = require "lib.writing"

local s = app.state
local SIDEWAYS = 8 -- columns

local function notTyping() return not s.searching end
local function inDiff() return actions.diff() ~= nil and notTyping() end
local function move(by) return function() actions.cursor().move(by) end end
local function page(by) return function() actions.cursor().page(by) end end
local function inChanges() return s.view == "changes" and notTyping() end
local function inBranches() return s.view == "branches" end

-- chords for shortcut(); run; when: whether they work now (always without one).
local KEYS = {
    { { "UpArrow", "K" }, move(-1), notTyping },
    { { "DownArrow", "J" }, move(1), notTyping },
    { { "PageUp" }, page(-1) },
    { { "PageDown" }, page(1) },
    { { "Space" }, staging.toggle, inChanges },
    { { "A" }, staging.toggleAll, inChanges },
    { { "C" }, writing.open, inChanges },
    { { "X" }, remote.abortMerge, inChanges },
    { { "S" }, branches.switch, inBranches },
    { { "N" }, new_branch.open, notTyping },
    { { "F" }, remote.fetch, notTyping },
    { { "P" }, remote.pull, notTyping },
    { { "Shift+P" }, remote.push, notTyping },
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

--- The keys worth saying now, the most useful ones first: { key, what, run }s. Letters as they are typed: in a terminal
--- a capital is another key.
function M.hints()
    local out = {}
    local function add(key, what, run) if what then out[#out + 1] = { key = key, what = what, run = run } end end
    if s.box ~= "" then
        add("Enter", ({ commit = "commit (Summary)", branch = "create" })[s.box])
        add("Tab", s.box ~= "problem" and "next" or nil)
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
    local free = not work.isTalking() -- for a change
    if not free then add("Esc", "stop", actions.back) end
    add("\u{2191}\u{2193}", inDiff() and "scroll" or "move")
    if inChanges() and free then
        add("Space", staging.verb(), staging.toggle)
        add("c", not writing.obstacle() and "commit" or nil, writing.open)
    end
    add("s", free and inBranches() and branches.canSwitch() and "switch" or nil, branches.switch)
    if free and inChanges() and repo.isMerging() then add("x", "abort merge", remote.abortMerge) end
    local ownFirst = s.view ~= "commits" and look.columns() < 64 -- else they wouldn't fit
    if ownFirst then add("Ctrl+Q", "quit", quit) end
    add("Enter", actions.enterHint(), actions.open)
    if free then add("Esc", actions.backTo(), actions.back) end
    if not ownFirst then add("Ctrl+Q", "quit", quit) end
    add("a", free and inChanges() and staging.allVerb() or nil, staging.toggleAll)
    add("\u{2190}\u{2192}", inDiff() and "sideways" or nil)
    if free then
        add("p", remote.canPull() and "pull" or nil, remote.pull)
        add("Shift+P", remote.canPush() and "push" or nil, remote.push)
        add("f", remote.canFetch() and "fetch" or nil, remote.fetch)
    end
    add("/", s.view == "commits" and "search" or nil, actions.search)
    add("n", free and new_branch.canStart() and "new branch" or nil, new_branch.open)
    add("Tab", #app.PARTS[s.view] > 1 and "next part" or nil, function() actions.nextPart(1) end)
    add("F5", "reload", actions.reload)
    add("F6", look.columns() >= 100 and "light or dark" or nil, look.switchTheme)
    return out
end

return M
