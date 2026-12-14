-- The keys worth saying now, for the line at the bottom.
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
local work = require "lib.work"
local writing = require "lib.writing"

local M = {}
local s = app.state
local ARROWS = "\u{2191}\u{2193}"
local NARROW, WIDE = 64, 100 -- columns: too few for a view's own keys and the others; enough for the theme's key too

local out -- what M.now() returns

-- `key`: as it is typed, as in a terminal a capital is another key; what: what it does, false or nil to leave it out;
-- run: for a press on it.
local function add(key, what, run)
    if what then out[#out + 1] = { key = key, what = what, run = run } end
end

local function addQuit() add("Ctrl+Q", not quitting.isWaiting() and "quit", quitting.start) end

local function addBox()
    if box.isOpen "commit" then add("Enter", writing.amending and "amend (Summary)" or "commit (Summary)") end
    if box.isOpen "branch" then add("Enter", "create") end
    if box.isOpen "stash" then add("Enter", "stash") end
    if box.isOpen "help" then add(ARROWS, help.scrolls() and "scroll") end
    add("Tab", not box.isOpen "problem" and not box.isOpen "help" and "next")
    add("Esc", "close")
    addQuit()
end

local function addSearch()
    add("Enter", "to the list", actions.open)
    add("Esc", "end search", actions.back)
    add(ARROWS, "move")
    addQuit()
end

local function inDiff() return actions.diff() ~= nil end

local function addCommit()
    if repo.isRebasing() then
        add("c", changes.count("Conflicts") == 0 and "continue rebase", joining.continue)
    else
        add("c", not writing.obstacle() and "commit", writing.open)
    end
end

-- A view's own keys, the ones that come first.
local FIRST = {
    changes = function()
        add("Space", picking.verb(), picking.toggle)
        if not inDiff() then addCommit() end
        add("x", joining.abortVerb(), joining.abort)
        add("X", repo.isRebasing() and "skip commit", joining.skip)
    end,
    commits = function()
        if not stashing.current() then return end
        add("Space", "bring back", stashing.pop)
        add("a", "and keep", stashing.apply)
        add("d", "delete", stashing.drop)
    end,
    branches = function()
        add("s", branches.canSwitch() and "switch", branches.switch)
        add("m", joining.canStart() and "merge", joining.merge)
        add("b", joining.canStart() and "rebase onto", joining.rebase)
        add("d", deleting.canStart() and "delete", deleting.start)
    end,
}

local function addChanges()
    add("a", staging.allVerb(), staging.toggleAll)
    add("r", reverting.verb(), reverting.file)
    add("R", reverting.allVerb(), reverting.all)
    add("A", not writing.amendObstacle() and "amend", writing.amend)
end

local function addView()
    local free = not work.isTalking() -- for a change
    local inChanges = s.view == "changes"
    local quitFirst = s.view ~= "commits" and look.columns() < NARROW

    if not free then add("Esc", actions.backTo(), actions.back) end
    add(ARROWS, s.view == "commits" and inDiff() and "scroll" or "move")
    if free then FIRST[s.view]() end
    if quitFirst then addQuit() end
    add("Enter", actions.enterHint(), actions.open)
    if free then add("Esc", actions.backTo(), actions.back) end
    if not quitFirst then addQuit() end
    if free and inChanges and inDiff() then
        add("v", not picking.isMarking() and picking.canMark() and "mark lines", picking.toggleMarking)
        addCommit()
    end
    add("?", "help", help.show)
    add("z", free and inChanges and not stashing.obstacle() and "stash", stashing.open)
    local stashes = repo.info.value and repo.info.value.stashes or 0
    add("Z", stashes > 0 and not stashing.isListed() and ("stashes (%d)"):format(stashes), stashing.list)
    if free and inChanges then addChanges() end
    add("\u{2190}\u{2192}", inDiff() and "sideways")
    if free then
        add("p", remote.canPull() and "pull", remote.pull)
        add("P", remote.canPush() and "push", remote.push)
        add("f", remote.canFetch() and "fetch", remote.fetch)
    end
    add("/", s.view == "commits" and "search", actions.search)
    add("n", free and new_branch.canStart() and "new branch", new_branch.open)
    add("Tab", #app.PARTS[s.view] > 1 and "next part", function() actions.nextPart(1) end)
    add("F5", "reload", actions.reload)
    add("F6", look.columns() >= WIDE and "light or dark", look.switchTheme)
end

--- The most useful ones first: { key, what, run }s.
function M.now()
    out = {}
    if quitting.isWaiting() then add("Ctrl+Q", "quit now", quitting.start) end
    if box.isAnyOpen() then addBox() elseif s.searching then addSearch() else addView() end
    return out
end

return M
