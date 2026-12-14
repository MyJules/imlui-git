-- Every key of the app: what it does, when, and what the help says of it. lib/hints.lua has the line at the bottom.
local actions = require "lib.actions"
local app = require "lib.app"
local box = require "lib.box"
local branches = require "lib.branches"
local changes = require "lib.changes"
local deleting = require "lib.deleting"
local help = require "lib.help"
local joining = require "lib.joining"
local look = require "lib.look"
local new_branch = require "lib.new_branch"
local picking = require "lib.picking"
local quitting = require "lib.quitting"
local remote = require "lib.remote"
local repo = require "lib.repo"
local reverting = require "lib.reverting"
local staging = require "lib.staging"
local stashing = require "lib.stashing"
local writing = require "lib.writing"

local s = app.state
local SIDEWAYS = 8 -- columns

local function notTyping() return not s.searching end
local function inDiff() return actions.diff() ~= nil and notTyping() end
local function inChanges() return s.view == "changes" and notTyping() end
local function inChangedDiff() return inChanges() and inDiff() end
local function inStashes() return stashing.isListed() and notTyping() end
local function inBranches() return s.view == "branches" end

-- `does`: a function of lib/cursor.lua.
local function cursor(does, by) return function() actions.cursor()[does](by) end end
local function sideways(by) return function() actions.sideways(by) end end
local function part(by) return function() actions.nextPart(by) end end
local function show(view) return function() app.show(view) end end

local function commit()
    if repo.isRebasing() then joining.continue() else writing.open() end
end

---@class Key
---@field [integer] string  the chords for shortcut()
---@field run fun()
---@field when? fun(): any  whether it works now
---@field inBoxes? boolean  it works in a box too
---@field typed? string  for the help: the key as it is typed. The second one of a pair has none
---@field what? string  for the help: what it does

-- The help's parts, each with its keys.
---@type { title: string, [integer]: Key }[]
local PARTS = {
    {
        title = "Anywhere",
        { "Slash", run = actions.search, when = notTyping, typed = "/", what = "Search the commits" },
        { "F2", run = show "commits", typed = "F2 F3 F4", what = "Commits, Changes, Branches" },
        { "F3", run = changes.show },
        { "F4", run = show "branches" },
        { "F5", run = actions.reload, typed = "F5", what = "Reload" },
        { "Shift+Slash", run = help.show, when = notTyping, typed = "? F1", what = "This help" },
        { "F1", run = help.show },
        { "F6", run = look.switchTheme, inBoxes = true, typed = "F6", what = "Light or dark" },
        { "Ctrl+Q", "Ctrl+C", run = quitting.start, inBoxes = true, typed = "Ctrl+Q", what = "Quit" },
    },
    {
        title = "Moving",
        { "UpArrow", "K", run = cursor("move", -1), when = notTyping, typed = "\u{2191} \u{2193}, k j",
          what = "Up and down" },
        { "DownArrow", "J", run = cursor("move", 1), when = notTyping },
        { "PageUp", run = cursor("page", -1), typed = "PgUp PgDn", what = "A screen up and down" },
        { "PageDown", run = cursor("page", 1) },
        { "Home", run = cursor "first", when = notTyping, typed = "Home End", what = "First and last" },
        { "End", run = cursor "last", when = notTyping },
        { "LeftArrow", "H", run = sideways(-SIDEWAYS), when = inDiff, typed = "\u{2190} \u{2192}, h l",
          what = "Sideways in a diff" },
        { "RightArrow", "L", run = sideways(SIDEWAYS), when = inDiff },
        { "Enter", "KeypadEnter", run = actions.open, typed = "Enter",
          what = "Deeper: commit, its files, a diff; a branch's commits" },
        { "Escape", run = actions.back, typed = "Esc", what = "One step back; stop a fetch or a push" },
        { "Tab", run = part(1), when = notTyping, typed = "Tab Shift+Tab", what = "Next and previous part" },
        { "Shift+Tab", run = part(-1), when = notTyping },
    },
    {
        title = "Changes",
        { "Space", run = picking.toggle, when = inChanges, typed = "Space",
          what = "Stage or unstage the file, or mark its conflict resolved; in the diff what has a bar at its left: "
              .. "the block of changed lines, the hunk or the marked lines" },
        { "V", run = picking.toggleMarking, when = inChangedDiff, typed = "v",
          what = "In the diff: mark lines for Space, from here to where you move; again or Esc ends it" },
        { "A", run = staging.toggleAll, when = inChanges, typed = "a",
          what = "Stage everything, or unstage it all; in the diff only its file" },
        { "R", run = reverting.file, when = inChanges, typed = "r",
          what = "Revert the file to what is staged, or a staged one to the last commit; delete an untracked one. "
              .. "It asks first" },
        { "Shift+R", run = reverting.all, when = inChanges, typed = "R",
          what = "Revert all that isn't staged; when nothing is left there, all that is" },
        { "C", run = commit, when = inChanges, typed = "c",
          what = "Commit what is staged; in a rebase: continue it" },
        { "Shift+A", run = writing.amend, when = inChanges, typed = "A",
          what = "Amend the last commit: its message, or with what is staged" },
        { "X", run = joining.abort, when = inChanges, typed = "x",
          what = "Abort a merge or a rebase. It asks first" },
        { "Shift+X", run = joining.skip, when = inChanges, typed = "X",
          what = "In a rebase: leave out the commit it is at. It asks first" },
    },
    {
        title = "Stashes",
        { "Z", run = stashing.open, when = inChanges, typed = "z",
          what = "In Changes: put aside what isn't committed: all of it, what is staged or the file" },
        { "Shift+Z", run = stashing.list, when = notTyping, typed = "Z",
          what = "The stashes; Enter shows what is in one" },
        { "Space", run = stashing.pop, when = inStashes, typed = "Space",
          what = "Bring the stash back into the files" },
        { "A", run = stashing.apply, when = inStashes, typed = "a", what = "Bring it back and keep it" },
        { "D", run = stashing.drop, when = inStashes, typed = "d", what = "Delete it. It asks first" },
    },
    {
        title = "Remote",
        { "F", run = remote.fetch, when = notTyping, typed = "f", what = "Fetch" },
        { "P", run = remote.pull, when = notTyping, typed = "p", what = "Pull" },
        { "Shift+P", run = remote.push, when = notTyping, typed = "P",
          what = "Push, or publish a new branch. It asks before it replaces commits on the remote" },
    },
    {
        title = "Branches",
        { "S", run = branches.switch, when = inBranches, typed = "s", what = "Switch to the branch" },
        { "M", run = joining.merge, when = inBranches, typed = "m",
          what = "Merge the branch into the one you are on" },
        { "B", run = joining.rebase, when = inBranches, typed = "b",
          what = "Rebase the one you are on onto the branch" },
        { "D", run = deleting.start, when = inBranches, typed = "d",
          what = "Delete the branch, or a remote's one on the remote. It asks first" },
        { "N", run = new_branch.open, when = notTyping, typed = "n",
          what = "New branch, from the selected branch or commit" },
    },
}
help.parts = PARTS

local always, usual = {}, {}
for _, keys in ipairs(PARTS) do
    for _, key in ipairs(keys) do table.insert(key.inBoxes and always or usual, key) end
end

-- For the text in a box, where the help has its own keys.
local IN_BOX = {
    { "PageUp", run = function() box.page(-1) end },
    { "PageDown", run = function() box.page(1) end },
}

-- Returns what takes them away again.
local function bindAll(keys)
    local stops = {}
    for _, key in ipairs(keys) do
        for _, chord in ipairs(key) do
            stops[#stops + 1] = shortcut(chord, function() if not key.when or key.when() then key.run() end end)
        end
    end
    return function()
        for _, stop in ipairs(stops) do stop() end
    end
end

local M = {}

function M.bind()
    bindAll(always)
    local unbind = bindAll(usual)
    -- A box has the keys for itself: what is typed in it is no command, and Tab moves in it.
    watch(s, "box", function(name)
        unbind()
        unbind = bindAll(name == "" and usual or name == "help" and help.KEYS or IN_BOX)
    end)
end

return M
