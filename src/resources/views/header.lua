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
local MANY = session.many -- repositories: a tab leads back to their list
local TABS = MANY and 48 or 38
local NARROW = MANY and 70 or 60 -- below it the tabs are their keys alone, and the folder's name gives way to the branch
local KEYS = MANY and 15 or 11   -- the tabs then
local UPSTREAM = 80 -- with room for its name

local function tab(key, title, view, open)
    local function on() return s.view == view end
    return Row {
        spacing = look.COLUMN, onPressedChanged = function(_, pressed) if pressed then open() end end,
        Text { key, color = function()
            return on() and look.columns() < NARROW and "primary" or "onSurfaceVariant"
        end },
        Text { title, color = function() return on() and "primary" or "onSurface" end,
               style = function() return on() and "titleSmall" or "bodyMedium" end,
               visible = function() return look.columns() >= NARROW end },
    }
end

return Row {
    spacing = 2 * look.COLUMN,
    Text { width = "fill", spans = function()
        local info = repo.info.value
        if not info then return { { repo.info.error and " No repository" or "", bold = true } } end
        local narrow = look.columns() < NARROW
        local detached = info.rebasing and "rebasing " or info.branch == "" and "detached at " or ""
        local apart = info.upstream ~= "" and format.apart(info) or ""
        -- Of a folder's repositories: which one of them it is, "2/10".
        local place = MANY and look.columns() >= UPSTREAM and ("  %d/%d"):format(repos_list.place()) or ""
        local free = look.columns() - (narrow and KEYS or TABS) - cells.width(detached .. apart .. place) - 5
        local name = cells.clean(info.name)
        -- The branch says more than the folder, which the terminal's title has too.
        if narrow then name = cells.firstPart(name, math.max(4, free - cells.width(repo.head()))) end
        name = " " .. name .. "  "
        local room = free - cells.width(name) + 3
        return {
            { name, bold = true },
            { detached, color = "onSurfaceVariant" },
            { cells.firstPart(repo.head(), math.max(6, room)), color = "primary", bold = true },
            { apart ~= "" and "  " .. apart or "", color = "warning" },
            { info.upstream ~= "" and look.columns() >= UPSTREAM and "  " .. info.upstream or "",
              color = "onSurfaceVariant" },
            { place, color = "onSurfaceVariant" },
        }
    end },
    MANY and tab("F1", "Repos", "repos", repos_list.back) or false,
    tab("F2", "Commits", "commits", function() app.show("commits") end),
    tab("F3", "Changes", "changes", changes.show),
    tab("F4", "Branches", "branches", function() app.show("branches") end),
    Spacer { width = 0 },
}
