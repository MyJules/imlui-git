-- What the keys and the mouse do.
local app = require "lib.app"
local branches = require "lib.branches"
local changes = require "lib.changes"
local commit = require "lib.commit"
local commits = require "lib.commits"
local diff = require "lib.diff"
local loader = require "lib.loader"
local picking = require "lib.picking"
local repos_list = require "lib.repos"
local session = require "lib.session"
local work = require "lib.work"

local s = app.state
local M = {}

local CURSORS = {
    commits = { list = commits.cursor, commit = commit.cursor, diff = commit.diff.cursor },
    changes = { files = changes.cursor, diff = changes.diff.cursor },
    branches = { list = branches.cursor },
}

--- What the arrows move.
function M.cursor() return CURSORS[s.view][s[s.view]] end

--- The diff that has the keys, or nil.
function M.diff()
    if s[s.view] ~= "diff" then return nil end
    return s.view == "commits" and commit.diff or changes.diff
end

function M.sideways(by)
    if M.diff() then diff.sideways(M.diff(), by) end
end

-- What Enter does in a part: a word for it and whether it can.
local OPENS = {
    commits = {
        list = { "open", function() return commits.current() ~= nil end },
        commit = { "diff", function() return commit.file() ~= nil or commit.isUnread() end },
    },
    changes = { files = { "diff", function() return changes.cursor.item() ~= nil end } },
    branches = { list = { "commits", function() return branches.cursor.item() ~= nil end } },
}

--- What Enter would open, nil for nothing.
function M.opens()
    local open = OPENS[s.view][s[s.view]]
    return open and open[2]() and open[1] or nil
end

--- What Enter says it does.
function M.enterHint()
    local inMessage = s.view == "commits" and s.commits == "commit" and not M.opens() and commit.hasFiles()
    return inMessage and "files" or M.opens()
end

--- Goes on to the details of what is selected.
function M.open()
    if s.searching then
        s.searching = false
    elseif s.view == "branches" then
        branches.open()
    elseif s.view == "commits" and s.commits == "commit" and not M.opens() then
        commit.toFiles() -- from the message
    elseif M.opens() then
        app.step(1)
        M.cursor().reveal()
    end
end

--- What Escape would go back to, nil for nothing.
function M.backTo()
    if picking.isMarking() then return "unmark" end
    if work.isTalking() then return "stop" end
    if s[s.view] ~= app.PARTS[s.view][1] then return "back" end
    if s.view == "commits" and s.search ~= "" then return "end search" end
    if s.view == "commits" and s.ref ~= "" then return "back to HEAD" end
    return session.many and "repositories" or nil
end

--- One step back.
function M.back()
    if s.searching then return commits.endSearch() end
    if picking.isMarking() then return picking.endMarking() end
    if work.isTalking() then return work.stop() end
    if app.step(-1) then return end
    if s.view == "commits" and s.search ~= "" then return commits.endSearch() end
    if s.view == "commits" and s.ref ~= "" then return commits.showRef("") end
    if session.many then repos_list.back() end
end

--- The keys to the next part, or to the one before with `by` -1; round at the ends.
function M.nextPart(by)
    if by > 0 and not M.opens() or not app.step(by) then
        local parts = app.PARTS[s.view]
        if by > 0 then app.toPart(s.view, parts[1]) else
            while M.opens() and app.step(1) do end
        end
    end
    M.cursor().reveal()
end

function M.search()
    commits.startSearch()
    searchField:focus()
end

function M.reload() loader.reloadAll() end

return M
