-- The repository, its branch and how far it is from its upstream; the views.
local app = require "lib.app"
local cells = require "lib.cells"
local changes = require "lib.changes"
local format = require "lib.format"
local look = require "lib.look"
local repo = require "lib.repo"
local repos_list = require "lib.repos"
local session = require "lib.session"

local s = app.state
-- In columns:
local NARROW = 60 -- below it the tabs are their keys alone, and the folder's name gives way to the branch
local UPSTREAM = 80 -- with room for its name
local GAP = 2 -- between the header's parts, as the Row below has them
local EDGE = 1 -- the empty Spacer at the end takes a column of the terminal too, as the tests find
local NAME, BRANCH = 4, 6 -- the least of the two that shows

-- The tabs, { key, title, view, open }: in a folder of repositories one leads back to their list.
local TABS = {
    { "F2", "Commits", "commits", function() app.show("commits") end },
    { "F3", "Changes", "changes", changes.show },
    { "F4", "Branches", "branches", function() app.show("branches") end },
}
if session.many then table.insert(TABS, 1, { "F1", "Repos", "repos", repos_list.back }) end

-- The columns the tabs take from the text before them, with their titles or their keys alone: each with the gap
-- before it, and the one at the end.
local function tabsWidth(titled)
    local width = GAP + EDGE
    for _, tab in ipairs(TABS) do
        width = width + GAP + cells.width(tab[1]) + (titled and 1 + cells.width(tab[2]) or 0)
    end
    return width
end
local TITLED, KEYS = tabsWidth(true), tabsWidth(false)

-- Of a folder's repositories: which one of them it is, "  2/10", where there is room for the upstream's name.
local function placeOf()
    return session.many and look.columns() >= UPSTREAM and ("  %d/%d"):format(repos_list.place()) or ""
end

-- What the header says beside the folder's name and the branch: { detached, apart, place, columns of the four and the
-- spaces around the name }. The two give way to the place, the upstream gives way to all.
local function around(info)
    local detached = info.rebasing and "rebasing " or info.branch == "" and "detached at " or ""
    local apart = info.upstream ~= "" and format.apart(info) or ""
    local place = placeOf()
    return detached, apart, place,
        3 + cells.width(detached) + (apart ~= "" and GAP + cells.width(apart) or 0) + cells.width(place)
end

-- Whether the tabs are their keys alone: on a narrow screen, or where their titles leave too little for the rest.
local function isNarrow()
    local info = repo.info.value
    if look.columns() < NARROW or not info then return look.columns() < NARROW end
    local _, _, _, fixed = around(info)
    local least = math.min(NAME, cells.width(info.name)) + math.min(BRANCH, cells.width(repo.head()))
    return look.columns() - TITLED - fixed < least
end

local function tab(key, title, view, open)
    local function on() return s.view == view end
    return Row {
        spacing = look.COLUMN, onPressedChanged = function(_, pressed) if pressed then open() end end,
        Text { key, color = function()
            return on() and isNarrow() and "primary" or "onSurfaceVariant"
        end },
        Text { title, color = function() return on() and "primary" or "onSurface" end,
               style = function() return on() and "titleSmall" or "bodyMedium" end,
               visible = function() return not isNarrow() end },
    }
end

local header = {
    spacing = GAP * look.COLUMN,
    Text { width = "fill", spans = function()
        local info = repo.info.value
        if not info then return { { repo.info.error and " No repository" or "", bold = true } } end
        local narrow = isNarrow()
        local detached, apart, place, fixed = around(info)
        local room = look.columns() - (narrow and KEYS or TITLED) - fixed -- for the folder's name and the branch
        local name, head = cells.clean(info.name), repo.head()
        -- The branch says more than the folder, which the terminal's title has too: on a narrow screen it gives way
        -- first, else where the branch would show too little of its own.
        if narrow then name = cells.firstPart(name, math.max(NAME, room - cells.width(head))) end
        head = cells.firstPart(head, math.max(BRANCH, room - cells.width(name)))
        name = cells.firstPart(name, math.max(NAME, room - cells.width(head)))
        local left = room - cells.width(name) - cells.width(head)
        local upstream = info.upstream ~= "" and look.columns() >= UPSTREAM and "  " .. info.upstream or ""
        return {
            { " " .. name .. "  ", bold = true },
            { detached, color = "onSurfaceVariant" },
            { head, color = "primary", bold = true },
            { apart ~= "" and "  " .. apart or "", color = "warning" },
            { cells.width(upstream) <= left and upstream or "", color = "onSurfaceVariant" },
            { place, color = "onSurfaceVariant" },
        }
    end },
}
for _, each in ipairs(TABS) do header[#header + 1] = tab(table.unpack(each)) end
header[#header + 1] = Spacer { width = 0 }
return Row(header)
