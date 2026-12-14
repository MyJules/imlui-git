-- The list of commits: HEAD's, a branch's or those a search finds, a page at a time.
local app = require "lib.app"
local cursor = require "lib.cursor"
local loader = require "lib.loader"

local s = app.state
local PAGE = 200   -- commits asked for at once
local AHEAD = 60   -- rows before the end at which the next ones are asked for
local TYPING = 200 -- ms without a key before a search starts

local M = {}

local asked, returnTo, headPlace
local loads = 0 -- how often the first page came: the next one belongs to it
M.page = loader.new {
    key = function() return s.view == "commits" and s.ref .. "\0" .. s.search or nil end,
    wait = function() return s.searching and TYPING or 0 end,
    ask = function(again)
        asked = again and math.max(PAGE, #M.rows()) or PAGE
        return git:log { ref = s.ref, search = s.search, count = asked }
    end,
    done = function(commits, again, old)
        M.more, loads = #commits >= asked, loads + 1
        local index = M.cursor.index
        local id = again and old[index] and old[index].id or returnTo
        returnTo = nil
        M.cursor.find(function(commit) return commit.id == id end, again and index or 1)
    end,
}
function M.rows() return M.page.value or {} end
M.cursor = cursor.row(M.rows)

local growing
M.nextPage = loader.new {
    key = function()
        local page = M.page
        if s.view ~= "commits" or not M.more or page.pending or page.key ~= page.valueKey then return nil end
        local list = M.cursor.list
        local reached = math.max(M.cursor.index, list and list.firstVisibleIndex + 30 or 0)
        return reached > #M.rows() - AHEAD and loads .. "\0" .. #M.rows() or nil
    end,
    ask = function()
        growing = M.rows()
        return git:log { ref = s.ref, search = s.search, skip = #growing, count = PAGE }
    end,
    done = function(commits)
        if growing ~= M.rows() then return end -- the first page came again meanwhile
        table.move(commits, 1, #commits, #growing + 1, growing)
        M.more = #commits >= PAGE
    end,
}

--- The selected commit, or nil.
function M.current() return M.cursor.item() end
local function currentId() return M.current() and M.current().id end

--- The commits of a branch or a tag; "": HEAD's, where they were left.
function M.showRef(name)
    if s.ref == "" and s.search == "" then headPlace = currentId() end
    returnTo = name == "" and headPlace or nil
    s.ref, s.search = name, ""
    app.toPart("commits", "list")
end

--- Takes the search away: the selected commit stays, among all of them.
function M.endSearch()
    s.searching = false
    if s.search == "" then return end
    returnTo, s.search = currentId(), ""
end

return M
