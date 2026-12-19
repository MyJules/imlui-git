-- The keys of the list of repositories, as lib/keys.lua has a repository's.
local box = require "lib.box"
local cursor = require "lib.cursor"
local help = require "lib.help"
local look = require "lib.look"
local repos_list = require "lib.repos"

local M = {}

-- The list's current line is lib/repos.lua's, which stays while a repository is open and follows its repository when
-- lines come and go: the cursor's index is always that one.
M.cursor = cursor.row(repos_list.lines)
M.cursor.index = nil
setmetatable(M.cursor, {
    __index = function(_, key) if key == "index" then return repos_list.at() end end,
    __newindex = function(row, key, value)
        if key == "index" then repos_list.select(value) else rawset(row, key, value) end
    end,
})

local function move(does, by) return function() M.cursor[does](by) end end
local function open(view) return function() repos_list.open(view) end end
local function busy() return repos_list.doing() ~= "" end
local function free(hint) return function() return not busy() and hint end end
local function opens() return repos_list.current() ~= nil and "open" end
local function hides() return repos_list.state.hiding and "show all" or "hide quiet" end

local function quitNow()
    repos_list.stop()
    quit()
end

local function reload() repos_list.read(true) end

local function toggleHiding() M.cursor.to(repos_list.toggleHiding()) end

---@type { title: string, [integer]: Key }[]
local PARTS = {
    {
        title = "Repositories",
        { "UpArrow", "K", run = move("move", -1), hint = "move", line = "move", typed = "\u{2191} \u{2193}, k j",
          description = "Up and down" },
        { "DownArrow", "J", run = move("move", 1), hint = "move", line = "move" },
        { "PageUp", run = move("page", -1), typed = "PgUp PgDn", description = "A screen up and down" },
        { "PageDown", run = move("page", 1) },
        { "Home", run = move "first", typed = "Home End", description = "First and last" },
        { "End", run = move "last" },
        { "Enter", "KeypadEnter", run = open(), hint = opens, line = "enter",
          description = "Open the repository: its Changes when it has some, else its Commits" },
        { "F2", run = open "commits", typed = "F2 F3 F4",
          description = "Open the repository's Commits, Changes or Branches" },
        { "F3", run = open "changes" },
        { "F4", run = open "branches" },
        { "F5", run = reload, hint = "reload", line = "reload", description = "Read them all again" },
        { "H", run = toggleHiding, hint = hides, line = "search",
          description = "Hide the repositories with nothing to do: clean, the same as their upstream, nothing under "
              .. "way and nothing that failed; again shows them" },
    },
    {
        title = "All of them",
        { "F", run = repos_list.fetch, hint = free "fetch all", line = "fetch", description = "Fetch in every one" },
        { "P", run = repos_list.pull, hint = free "pull all", line = "pull",
          description = "Pull every one whose branch only has to move forward. One that went apart from its "
              .. "upstream is left as it is: open it and pull there" },
        { "Shift+P", run = repos_list.push, hint = free "push all", line = "push",
          description = "Push every one that has new commits, and publish new branches. It asks first, and never "
              .. "replaces commits on a remote" },
        { "Escape", run = repos_list.stop, when = repos_list.canStop, hint = "stop", line = "now",
          description = "Stop the fetch, the pull or the push" },
    },
    {
        title = "Anywhere",
        { "Shift+Slash", run = help.show, hint = "help", line = "help", typed = "? F1", description = "This help" },
        { "F1", run = help.show },
        { "F6", run = look.switchTheme, inBoxes = true, description = "Light or dark" },
        { "Ctrl+Q", "Ctrl+C", run = quitNow, inBoxes = true, hint = "quit", line = "quit", typed = "Ctrl+Q, Ctrl+C",
          description = "Quit" },
    },
}
help.parts = PARTS

--- Every key, in the order of the help.
---@type Key[]
M.all = {}
for _, keys in ipairs(PARTS) do table.move(keys, 1, #keys, #M.all + 1, M.all) end

M.isAnyBoxOpen = box.isAnyOpen

return M
