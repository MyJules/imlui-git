-- Every key of the app: what it does, when, and what the line at the bottom and the help say of it. views/keys.lua
-- makes them Shortcuts; a box has the keys of its own.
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
local repos_list = require "lib.repos"
local reverting = require "lib.reverting"
local session = require "lib.session"
local staging = require "lib.staging"
local stashing = require "lib.stashing"
local work = require "lib.work"
local writing = require "lib.writing"

local s = app.state
local SIDEWAYS = 8 -- columns
local NARROW, WIDE = 64, 100 -- columns: too few for a view's own keys and the others; enough for the theme's key too

local function typing() return s.searching end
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

-- The hints: what the line says of a key now, nil or false for nothing.

--- `hint` (a text, or a function that returns one) while nothing talks to a remote: then the line has room for the
--- key that stops it.
local function free(hint)
    return function()
        if work.isTalking() then return nil end
        if type(hint) == "function" then return hint() end
        return hint
    end
end
--- `hint` where it is true that `can()`.
local function onlyIf(can, hint) return free(function() return can() and hint end) end

local function moves() return s.view == "commits" and actions.diff() ~= nil and "scroll" or "move" end
local function enters() return notTyping() and actions.enterHint() end
local function backs() return notTyping() and actions.backTo() end
local function quits() return quitting.isWaiting() and "quit now" or "quit" end
local function searches() return s.view == "commits" and "search" end
local function parts() return #app.PARTS[s.view] > 1 and "next part" end
local function themes() return look.columns() >= WIDE and "light or dark" end
local function commits()
    if repo.isRebasing() then return not changes.conflict() and "continue rebase" end
    return not writing.obstacle() and "commit"
end
local function marks() return not picking.isMarking() and picking.canMark() and "mark lines" end
local function stashes()
    local count = repo.info.value and repo.info.value.stashes or 0
    return count > 0 and not stashing.isListed() and ("stashes (%d)"):format(count)
end
local function noAmendObstacle() return not writing.amendObstacle() end
local function noStashObstacle() return not stashing.obstacle() end

-- Their places in the line (lib/line.lua).
local function quitsAt()
    if quitting.isWaiting() then return "now" end
    local early = s.view ~= "commits" and look.columns() < NARROW and not box.isAnyOpen()
    return early and "quitEarly" or "quit"
end
local function backsAt() return work.isTalking() and "now" or "back" end
local function commitsAt() return actions.diff() ~= nil and "diff" or "own" end

---@class Key
---@field [integer] string  the chords: any of them, the first one shown
---@field run? fun()  nil: only a hint, for a key that something else takes
---@field when? fun(): boolean  whether it works now
---@field inBoxes? boolean  it works in a box too
---@field hint? string|fun(): string|false|nil  for the line at the bottom: what it does, in a word or two
---@field line? string|fun(): string  its place in that line (lib/line.lua)
---@field typed? string  for the help: the keys, where the first chord as it is typed doesn't say them all
---@field description? string  for the help: what it does. The second one of a pair has none

-- The help's parts, each with its keys.
---@type { title: string, [integer]: Key }[]
local PARTS = {
    {
        title = "Anywhere",
        { "Slash", run = actions.search, when = notTyping, hint = searches, line = "search",
          description = "Search the commits" },
        { "F2", run = show "commits", typed = "F2 F3 F4", description = "Commits, Changes, Branches" },
        { "F3", run = changes.show },
        { "F4", run = show "branches" },
        { "F5", run = actions.reload, hint = "reload", line = "reload", description = "Reload" },
        { "Shift+Slash", run = help.show, when = notTyping, hint = "help", line = "help",
          typed = session.many and "?" or "? F1", description = "This help" },
        session.many and { "F1", run = repos_list.back,
                           description = "Back to the list of repositories; Esc too, where it has nothing else to do" }
            or { "F1", run = help.show },
        { "F6", run = look.switchTheme, inBoxes = true, hint = themes, line = "theme", description = "Light or dark" },
        { "Ctrl+Q", "Ctrl+C", run = quitting.start, inBoxes = true, hint = quits, line = quitsAt,
          typed = "Ctrl+Q, Ctrl+C", description = "Quit" },
    },
    {
        title = "Moving",
        { "UpArrow", "K", run = cursor("move", -1), when = notTyping, hint = moves, line = "move",
          typed = "\u{2191} \u{2193}, k j", description = "Up and down" },
        { "DownArrow", "J", run = cursor("move", 1), when = notTyping, hint = moves, line = "move" },
        -- The search field takes these itself.
        { "UpArrow", when = typing, hint = "move", line = "typed" },
        { "DownArrow", when = typing, hint = "move", line = "typed" },
        { "Enter", when = typing, hint = "to the list", line = "enter" },
        { "Escape", when = typing, hint = "end search", line = backsAt },
        { "PageUp", run = cursor("page", -1), typed = "PgUp PgDn", description = "A screen up and down" },
        { "PageDown", run = cursor("page", 1) },
        { "Home", run = cursor "first", when = notTyping, typed = "Home End", description = "First and last" },
        { "End", run = cursor "last", when = notTyping },
        { "LeftArrow", "H", run = sideways(-SIDEWAYS), when = inDiff, hint = "sideways", line = "sideways",
          typed = "\u{2190} \u{2192}, h l", description = "Sideways in a diff" },
        { "RightArrow", "L", run = sideways(SIDEWAYS), when = inDiff, hint = "sideways", line = "sideways" },
        { "Enter", "KeypadEnter", run = actions.open, hint = enters, line = "enter",
          description = "Deeper: commit, its files, a diff; a branch's commits" },
        { "Escape", run = actions.back, hint = backs, line = backsAt,
          description = "One step back; stop a fetch or a push" },
        { "Tab", run = part(1), when = notTyping, hint = parts, line = "part", typed = "Tab Shift+Tab",
          description = "Next and previous part" },
        { "Shift+Tab", run = part(-1), when = notTyping },
    },
    {
        title = "Changes",
        { "Space", run = picking.toggle, when = inChanges, hint = free(picking.verb), line = "own",
          description = "Stage or unstage the file, or mark its conflict resolved; in the diff what has a bar at its "
              .. "left: the block of changed lines, the hunk or the marked lines" },
        { "V", run = picking.toggleMarking, when = inChangedDiff, hint = free(marks), line = "diff",
          description = "In the diff: mark lines for Space, from here to where you move; again or Esc ends it" },
        { "A", run = staging.toggleAll, when = inChanges, hint = free(staging.allVerb), line = "changes",
          description = "Stage everything, or unstage it all; in the diff only its file" },
        { "R", run = reverting.file, when = inChanges, hint = free(reverting.verb), line = "changes",
          description = "Revert the file to what is staged, or a staged one to the last commit; delete an untracked "
              .. "one. It asks first" },
        { "Shift+R", run = reverting.all, when = inChanges, hint = free(reverting.allVerb), line = "changes",
          description = "Revert all that isn't staged; when nothing is left there, all that is" },
        { "C", run = commit, when = inChanges, hint = free(commits), line = commitsAt,
          description = "Commit what is staged; in a rebase: continue it" },
        { "Shift+A", run = writing.amend, when = inChanges, hint = onlyIf(noAmendObstacle, "amend"), line = "changes",
          description = "Amend the last commit: its message, or with what is staged" },
        { "X", run = joining.abort, when = inChanges, hint = free(joining.abortVerb), line = "own",
          description = "Abort a merge or a rebase. It asks first" },
        { "Shift+X", run = joining.skip, when = inChanges, hint = onlyIf(joining.canSkip, "skip commit"), line = "own",
          description = "In a rebase that has stopped for conflicts: leave out the commit it is at. It asks first" },
    },
    {
        title = "Stashes",
        { "Z", run = stashing.open, when = inChanges, hint = onlyIf(noStashObstacle, "stash"), line = "stash",
          description = "In Changes: put aside what isn't committed: all of it, what is staged or the file" },
        { "Shift+Z", run = stashing.list, when = notTyping, hint = stashes, line = "stash",
          description = "The stashes; Enter shows what is in one" },
        { "Space", run = stashing.pop, when = inStashes, hint = onlyIf(stashing.current, "bring back"), line = "own",
          description = "Bring the stash back into the files" },
        { "A", run = stashing.apply, when = inStashes, hint = onlyIf(stashing.current, "and keep"), line = "own",
          description = "Bring it back and keep it" },
        { "D", run = stashing.drop, when = inStashes, hint = onlyIf(stashing.current, "delete"), line = "own",
          description = "Delete it. It asks first" },
    },
    {
        title = "Remote",
        { "F", run = remote.fetch, when = notTyping, hint = onlyIf(remote.canFetch, "fetch"), line = "fetch",
          description = "Fetch" },
        { "P", run = remote.pull, when = notTyping, hint = onlyIf(remote.canPull, "pull"), line = "pull",
          description = "Pull" },
        { "Shift+P", run = remote.push, when = notTyping, hint = onlyIf(remote.canPush, "push"), line = "push",
          description = "Push, or publish a new branch. It asks before it replaces commits on the remote" },
    },
    {
        title = "Branches",
        { "S", run = branches.switch, when = inBranches, hint = onlyIf(branches.canSwitch, "switch"), line = "own",
          description = "Switch to the branch" },
        { "M", run = joining.merge, when = inBranches, hint = onlyIf(joining.canStart, "merge"), line = "own",
          description = "Merge the branch into the one you are on" },
        { "B", run = joining.rebase, when = inBranches, hint = onlyIf(joining.canStart, "rebase onto"), line = "own",
          description = "Rebase the one you are on onto the branch" },
        { "D", run = deleting.start, when = inBranches, hint = onlyIf(deleting.canStart, "delete"), line = "own",
          description = "Delete the branch, or a remote's one on the remote. It asks first" },
        { "N", run = new_branch.open, when = notTyping, hint = onlyIf(new_branch.canStart, "new branch"),
          line = "branch", description = "New branch, from the selected branch or commit" },
    },
}
-- In a folder of repositories: the next one of the list and the one before.
if session.many then
    local function step(by) return function() repos_list.step(by, s.view) end end
    local moving = PARTS[2]
    moving[#moving + 1] = { "RightBracket", run = step(1), when = notTyping, typed = "] [",
                            description = "The next repository of the list, or the one before, in the same view" }
    moving[#moving + 1] = { "LeftBracket", run = step(-1), when = notTyping }
end
help.parts = PARTS

local M = {}

--- Every key, in the order of the help.
---@type Key[]
M.all = {}
for _, keys in ipairs(PARTS) do table.move(keys, 1, #keys, #M.all + 1, M.all) end

return M
