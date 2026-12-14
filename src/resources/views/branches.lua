-- Branches, remote branches and tags, each with its last commit.
local branches = require "lib.branches"
local pieces = require "views.pieces"
local format = require "lib.format"
local look = require "lib.look"
local pane = require "views.pane"
local repo = require "lib.repo"
local row = require "views.row"

local list = { view = "branches", part = "list", cursor = branches.cursor }

local function wide() return look.columns() >= 76 end

return {
    pane {
        view = "branches", part = "list", cursor = branches.cursor, loader = branches.refs, itemHeight = look.ROW,
        model = branches.rows,
        delegate = function(item, index)
            local ref = item.ref
            if not ref then return pieces.heading(item) end
            return row(list, index, {
                Text { ref.current and "*" or "", width = look.COLUMN, color = "primary" },
                Text { ref.name, width = function() return wide() and look.columns() // 3 * look.COLUMN or "fill" end,
                       color = ref.current and "primary" or nil, style = ref.current and "titleSmall" or nil },
                Text { format.apart(ref), width = 9 * look.COLUMN, color = look.tag, visible = ref.kind == "branch" },
                Text { ref.subject, width = "fill", color = "onSurfaceVariant", visible = wide },
                Text { text = function() return format.ago(ref.time) end, width = 8 * look.COLUMN, align = "end", color = "onSurfaceVariant" },
            })
        end,
        title = function() return "Branches and tags" end,
        note = function() return "" end,
        message = function()
            if #branches.rows() > 0 then return nil end
            if repo.isEmpty() then return "No branches yet", "The first commit makes one." end
            return "No branches", ""
        end,
    },
}
