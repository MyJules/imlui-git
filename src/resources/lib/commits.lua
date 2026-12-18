-- The list of commits: HEAD's, a branch's or those a search finds, a page at a time.
local app = require "lib.app"
local cursor = require "lib.cursor"
local loader = require "lib.loader"
local place = require "lib.place"

local s = app.state
local PAGE = 200   -- commits asked for at once
local AHEAD = 60   -- rows before the end at which the next ones are asked for
local FARTHEST = 10000 -- commits asked for to find one again
local SCREEN = 30  -- rows: about what shows below a list's first visible one
local TYPING = 200 -- ms without a key before a search starts

local STASHES = "stash@{}" -- the `ref` for the stashes: no branch or tag can have this name

local M = {}

--- Whether the list is the stashes'.
function M.hasStashes() return s.ref == STASHES end

-- What to ask git:log() for.
local function query(q)
    if M.hasStashes() then q.stashes = true else q.ref = s.ref end
    q.search = s.search
    return q
end

function M.rows() return M.page.value or {} end
M.cursor = cursor.row(M.rows)

--- The selected commit, or nil.
function M.current() return M.cursor.item() end
local function currentId() return M.current() and M.current().id end

local function has(commits, id)
    for _, commit in ipairs(commits) do
        if commit.id == id then return true end
    end
    return false
end

-- Whether the selected commit isn't in the history any more, as after an amend: one after it is.
local function isReplaced(commits)
    local ids = {}
    for _, commit in ipairs(commits) do ids[commit.id] = true end
    for i = M.cursor.index + 1, #M.rows() do
        if ids[M.rows()[i].id] then return not ids[currentId()] end
    end
    return false
end

local function pageKey() return s.ref .. "\0" .. s.search end

local asked
local afresh, fresh = false, false -- the next first page is another branch's; the one that was asked for last is
-- The commits to go back to: once the next list is there, from a branch, from a search that found nothing.
local returnTo, headPlace, searchPlace
local loads = 0 -- how often the first page came: the next one belongs to it
M.page = loader.new {
    key = function() return s.view == "commits" and pageKey() or nil end,
    wait = function() return s.searching and TYPING or 0 end,
    ask = function(again)
        fresh, afresh = afresh, false
        -- After a switch the selected commit may be in no page of the other branch: it isn't looked for.
        local wanted = returnTo or again and not fresh and currentId()
        local function ask(count)
            asked = count
            return git:log(query { count = count }):next(function(commits)
                if not wanted or #commits < count or count >= FARTHEST or has(commits, wanted)
                    or again and isReplaced(commits) then return commits end
                return ask(FARTHEST)
            end)
        end
        return ask(again and math.max(PAGE, #M.rows()) or PAGE)
    end,
    done = function(commits, again, old)
        M.more, loads = #commits >= asked, loads + 1
        local index = M.cursor.index
        local kept = again and not fresh
        local id = kept and old[index] and old[index].id or returnTo
        returnTo = nil
        local function is(commit) return commit.id == id end
        if kept then place.keep(M.cursor, is, index) else M.cursor.find(is, 1) end
    end,
}
local growing
M.nextPage = loader.new {
    key = function()
        local page = M.page
        if s.view ~= "commits" or not M.more or page.pending or page.key ~= page.valueKey then return nil end
        local list = M.cursor.list
        local reached = math.max(M.cursor.index, list and list.firstVisibleIndex + math.max(SCREEN, M.cursor.rows()) or 0)
        return reached > #M.rows() - AHEAD and loads .. "\0" .. #M.rows() or nil
    end,
    ask = function()
        growing = M.rows()
        return git:log(query { skip = #growing, count = PAGE })
    end,
    done = function(commits)
        if growing ~= M.rows() then return end -- the first page came again meanwhile
        if M.page.pending then -- it comes as long as the list was when it was asked for, and would cut these off
            M.nextPage.stale = true
            return
        end
        local last, new = growing[#growing].id, 1
        for i, commit in ipairs(commits) do -- commits made meanwhile moved the rest down: some came before
            if commit.id == last then new = i + 1 end
        end
        table.move(commits, new, #commits, #growing + 1, growing)
        M.more = #commits >= PAGE
    end,
}

--- The commits of a branch or a tag; "": HEAD's, where they were left.
function M.showRef(name)
    if s.ref == "" then headPlace = currentId() or searchPlace end
    s.ref, s.search = name, ""
    returnTo = name == "" and M.page.valueKey ~= pageKey() and headPlace or nil
    app.toPart("commits", "list")
end

function M.showStashes() M.showRef(STASHES) end

--- HEAD is on another branch now: its commits show from their top.
function M.startAfresh()
    if s.ref == "" and s.search == "" then afresh = true end
end

--- A branch is gone: HEAD's commits show instead of its ones.
function M.forget(name)
    if s.ref == name then s.ref = "" end
end

--- Starts typing a search, or goes on with the one there is.
function M.startSearch()
    if s.search == "" then searchPlace = currentId() end
    app.toPart("commits", "list")
    s.searching = true
end

--- Takes the search away: the selected commit stays, among all of them.
function M.endSearch()
    s.searching, s.search = false, ""
    if M.page.valueKey ~= pageKey() then returnTo = currentId() or searchPlace end
end

return M
