-- Every key of the app: what it does, when, and what the help and the line at the bottom say of it.
local actions = require "lib.actions"
local app = require "lib.app"
local changes = require "lib.changes"
local commits = require "lib.commits"
local branches = require "lib.branches"
local deleting = require "lib.deleting"
local help = require "lib.help"
local joining = require "lib.joining"
local long_text = require "views.long_text"
local look = require "lib.look"
local new_branch = require "lib.new_branch"
local picking = require "lib.picking"
local quitting = require "lib.quitting"
local remote = require "lib.remote"
local repo = require "lib.repo"
local reverting = require "lib.reverting"
local staging = require "lib.staging"
local stashing = require "lib.stashing"
local work = require "lib.work"
local writing = require "lib.writing"

local s = app.state
local SIDEWAYS = 8 -- columns

local function notTyping() return not s.searching end
local function inDiff() return actions.diff() ~= nil and notTyping() end
local function move(by) return function() actions.cursor().move(by) end end
local function page(by) return function() actions.cursor().page(by) end end
local function inChanges() return s.view == "changes" and notTyping() end
local function inStashes() return stashing.isListed() and notTyping() end
local function inBranches() return s.view == "branches" end

local function commit()
    if repo.isRebasing() then joining.continue() else writing.open() end
end

-- The help's parts, in its order.
local ANYWHERE, MOVING, CHANGES, STASHES, REMOTE, BRANCHES = "Anywhere", "Moving", "Changes", "Stashes", "Remote", "Branches"

-- chords for shortcut(); run; when: whether they work now (always without one); help: the part of it, the keys as they
-- are typed, what they do.
local KEYS = {
    { { "UpArrow", "K" }, move(-1), notTyping, help = { MOVING, "\u{2191} \u{2193}, k j", "Up and down" } },
    { { "DownArrow", "J" }, move(1), notTyping },
    { { "PageUp" }, page(-1), help = { MOVING, "PgUp PgDn", "A screen up and down" } },
    { { "PageDown" }, page(1) },
    { { "Space" }, picking.toggle, inChanges, help = { CHANGES, "Space", "Stage or unstage the file, or mark its conflict resolved; in the diff what has a bar at its left: the block of changed lines, the hunk or the marked lines" } },
    { { "V" }, picking.toggleMarking, function() return inChanges() and inDiff() end, help = { CHANGES, "v", "In the diff: mark lines for Space, from here to where you move; again or Esc ends it" } },
    { { "A" }, staging.toggleAll, inChanges, help = { CHANGES, "a", "Stage everything, or unstage it all; in the diff only its file" } },
    { { "R" }, reverting.file, inChanges, help = { CHANGES, "r", "Revert the file to what is staged, or a staged one to the last commit; delete an untracked one. It asks first" } },
    { { "Shift+R" }, reverting.all, inChanges, help = { CHANGES, "R", "Revert all that isn't staged; when nothing is left there, all that is" } },
    { { "C" }, commit, inChanges, help = { CHANGES, "c", "Commit what is staged; in a rebase: continue it" } },
    { { "Shift+A" }, writing.amend, inChanges, help = { CHANGES, "A", "Amend the last commit: its message, or with what is staged" } },
    { { "X" }, joining.abort, inChanges, help = { CHANGES, "x", "Abort a merge or a rebase. It asks first" } },
    { { "Shift+X" }, joining.skip, inChanges, help = { CHANGES, "X", "In a rebase: leave out the commit it is at. It asks first" } },
    { { "Z" }, stashing.open, inChanges, help = { STASHES, "z", "In Changes: put aside what isn't committed: all of it, what is staged or the file" } },
    { { "Shift+Z" }, stashing.list, notTyping, help = { STASHES, "Z", "The stashes; Enter shows what is in one" } },
    { { "Space" }, stashing.pop, inStashes, help = { STASHES, "Space", "Bring the stash back into the files" } },
    { { "A" }, stashing.apply, inStashes, help = { STASHES, "a", "Bring it back and keep it" } },
    { { "D" }, stashing.drop, inStashes, help = { STASHES, "d", "Delete it. It asks first" } },
    { { "S" }, branches.switch, inBranches, help = { BRANCHES, "s", "Switch to the branch" } },
    { { "M" }, joining.merge, inBranches, help = { BRANCHES, "m", "Merge the branch into the one you are on" } },
    { { "B" }, joining.rebase, inBranches, help = { BRANCHES, "b", "Rebase the one you are on onto the branch" } },
    { { "D" }, deleting.start, inBranches, help = { BRANCHES, "d", "Delete the branch, or a remote's one on the remote. It asks first" } },
    { { "N" }, new_branch.open, notTyping, help = { BRANCHES, "n", "New branch, from the selected branch or commit" } },
    { { "F" }, remote.fetch, notTyping, help = { REMOTE, "f", "Fetch" } },
    { { "P" }, remote.pull, notTyping, help = { REMOTE, "p", "Pull" } },
    { { "Shift+P" }, remote.push, notTyping, help = { REMOTE, "P", "Push, or publish a new branch. It asks before it replaces commits on the remote" } },
    { { "Home" }, function() actions.cursor().first() end, notTyping, help = { MOVING, "Home End", "First and last" } },
    { { "End" }, function() actions.cursor().last() end, notTyping },
    { { "LeftArrow", "H" }, function() actions.sideways(-SIDEWAYS) end, inDiff, help = { MOVING, "\u{2190} \u{2192}, h l", "Sideways in a diff" } },
    { { "RightArrow", "L" }, function() actions.sideways(SIDEWAYS) end, inDiff },
    { { "Enter", "KeypadEnter" }, actions.open, help = { MOVING, "Enter", "Deeper: commit, its files, a diff; a branch's commits" } },
    { { "Escape" }, actions.back, help = { MOVING, "Esc", "One step back; stop a fetch or a push" } },
    { { "Tab" }, function() actions.nextPart(1) end, notTyping, help = { MOVING, "Tab Shift+Tab", "Next and previous part" } },
    { { "Shift+Tab" }, function() actions.nextPart(-1) end, notTyping },
    { { "Slash" }, actions.search, notTyping, help = { ANYWHERE, "/", "Search the commits" } },
    { { "F2" }, function() app.show("commits") end, help = { ANYWHERE, "F2 F3 F4", "Commits, Changes, Branches" } },
    { { "F3" }, changes.show },
    { { "F4" }, function() app.show("branches") end },
    { { "F5" }, actions.reload, help = { ANYWHERE, "F5", "Reload" } },
    { { "Shift+Slash" }, help.show, notTyping, help = { ANYWHERE, "? F1", "This help" } },
    { { "F1" }, help.show },
}
-- These work in a box too.
local ALWAYS = {
    { { "F6" }, look.switchTheme, help = { ANYWHERE, "F6", "Light or dark" } },
    { { "Ctrl+Q", "Ctrl+C" }, quitting.start, help = { ANYWHERE, "Ctrl+Q", "Quit" } },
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
        unbind = bindAll(box == "" and KEYS or box == "help" and help.KEYS or {})
    end)
end

-- What the help shows: the parts in their order, each with its keys.
for _, title in ipairs { ANYWHERE, MOVING, CHANGES, STASHES, REMOTE, BRANCHES } do
    local part = { title = title }
    for _, keys in ipairs { KEYS, ALWAYS } do
        for _, key in ipairs(keys) do
            if key.help and key.help[1] == title then part[#part + 1] = { key = key.help[2], what = key.help[3] } end
        end
    end
    help.parts[#help.parts + 1] = part
end

--- The keys worth saying now, the most useful ones first: { key, what, run }s. Letters as they are typed: in a terminal
--- a capital is another key.
function M.hints()
    local out = {}
    local function add(key, what, run) if what then out[#out + 1] = { key = key, what = what, run = run } end end
    local isWaiting = quitting.isWaiting()
    if isWaiting then add("Ctrl+Q", "quit now", quitting.start) end
    local function addQuit() add("Ctrl+Q", not isWaiting and "quit" or nil, quitting.start) end
    if s.box ~= "" then
        add("Enter", ({ commit = writing.amending and "amend (Summary)" or "commit (Summary)", branch = "create", stash = "stash" })[s.box])
        if s.box == "help" then add("\u{2191}\u{2193}", help.scrolls() and "scroll" or nil) end
        add("Tab", s.box ~= "problem" and s.box ~= "help" and "next" or nil)
        add("Esc", "close")
        addQuit()
        return out
    end
    if s.searching then
        add("Enter", "to the list", actions.open)
        add("Esc", "end search", actions.back)
        add("\u{2191}\u{2193}", "move")
        addQuit()
        return out
    end
    local free = not work.isTalking() -- for a change
    if not free then add("Esc", actions.backTo(), actions.back) end
    add("\u{2191}\u{2193}", s.view == "commits" and inDiff() and "scroll" or "move")
    local picks = inChanges() and inDiff()
    if inChanges() and free then add("Space", picking.verb(), picking.toggle) end
    local function addCommit()
        if not inChanges() or not free then return end
        if repo.isRebasing() then
            add("c", changes.count("Conflicts") == 0 and "continue rebase" or nil, joining.continue)
        else
            add("c", not writing.obstacle() and "commit" or nil, writing.open)
        end
    end
    if not picks then addCommit() end
    if inStashes() and free and stashing.current() then
        add("Space", "bring back", stashing.pop)
        add("a", "and keep", stashing.apply)
        add("d", "delete", stashing.drop)
    end
    add("s", free and inBranches() and branches.canSwitch() and "switch" or nil, branches.switch)
    if free and inBranches() and joining.canStart() then
        add("m", "merge", joining.merge)
        add("b", "rebase onto", joining.rebase)
    end
    add("d", free and inBranches() and deleting.canStart() and "delete" or nil, deleting.start)
    if free and inChanges() then
        add("x", joining.abortVerb(), joining.abort)
        add("X", repo.isRebasing() and "skip commit" or nil, joining.skip)
    end
    local ownFirst = s.view ~= "commits" and look.columns() < 64 -- else they wouldn't fit
    if ownFirst then addQuit() end
    add("Enter", actions.enterHint(), actions.open)
    if free then add("Esc", actions.backTo(), actions.back) end
    if not ownFirst then addQuit() end
    if picks then
        add("v", free and not picking.isMarking() and picking.canMark() and "mark lines" or nil, picking.toggleMarking)
        addCommit()
    end
    add("?", "help", help.show)
    add("z", free and inChanges() and not stashing.obstacle() and "stash" or nil, stashing.open)
    local stashes = repo.info.value and repo.info.value.stashes or 0
    add("Z", stashes > 0 and not stashing.isListed() and ("stashes (%d)"):format(stashes) or nil, stashing.list)
    add("a", free and inChanges() and staging.allVerb() or nil, staging.toggleAll)
    add("r", free and inChanges() and reverting.verb() or nil, reverting.file)
    add("R", free and inChanges() and reverting.allVerb() or nil, reverting.all)
    add("A", free and inChanges() and not writing.amendObstacle() and "amend" or nil, writing.amend)
    add("\u{2190}\u{2192}", inDiff() and "sideways" or nil)
    if free then
        add("p", remote.canPull() and "pull" or nil, remote.pull)
        add("P", remote.canPush() and "push" or nil, remote.push)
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
