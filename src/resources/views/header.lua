-- The repository, its branch and how far it is from its upstream; the views.
local app = require "lib.app"
local cells = require "lib.cells"
local changes = require "lib.changes"
local format = require "lib.format"
local look = require "lib.look"
local repo = require "lib.repo"

local s = app.state
-- In columns:
local TABS = 38
local UPSTREAM = 80 -- with room for its name

local function tab(key, title, view, open)
    local function on() return s.view == view end
    return Row {
        spacing = look.COLUMN, onPressedChanged = function(_, pressed) if pressed then open() end end,
        Text { key, color = "onSurfaceVariant" },
        Text { title, color = function() return on() and "primary" or "onSurface" end,
               style = function() return on() and "titleSmall" or "bodyMedium" end },
    }
end

return Row {
    spacing = 2 * look.COLUMN,
    Text { width = "fill", spans = function()
        local info = repo.info.value
        if not info then return { { repo.info.error and " No repository" or "", bold = true } } end
        local name = " " .. cells.clean(info.name) .. "  "
        local detached = info.rebasing and "rebasing " or info.branch == "" and "detached at " or ""
        local apart = info.upstream ~= "" and format.apart(info) or ""
        local room = look.columns() - TABS - cells.width(name .. detached .. apart) - 2
        return {
            { name, bold = true },
            { detached, color = "onSurfaceVariant" },
            { cells.firstPart(repo.head(), math.max(6, room)), color = "primary", bold = true },
            { apart ~= "" and "  " .. apart or "", color = look.tag() },
            { info.upstream ~= "" and look.columns() >= UPSTREAM and "  " .. info.upstream or "",
              color = "onSurfaceVariant" },
        }
    end },
    tab("F2", "Commits", "commits", function() app.show("commits") end),
    tab("F3", "Changes", "changes", changes.show),
    tab("F4", "Branches", "branches", function() app.show("branches") end),
    Spacer { width = 0 },
}
