-- The work tree: the changed files in groups, and the selected one's diff.
local cells = require "views.cells"
local changes = require "lib.changes"
local diff = require "views.diff"
local look = require "lib.look"
local pane = require "views.pane"
local row = require "views.row"

local files = { view = "changes", part = "files", cursor = changes.cursor }

local function currentFile()
    local item = changes.cursor.item()
    return item and item.file
end

return {
    pane {
        view = "changes", part = "files", cursor = changes.cursor, loader = changes.status, itemHeight = 16,
        model = changes.rows,
        delegate = function(item, index)
            if item.header then return cells.heading(item) end
            return row(files, index, {
                cells.change(item.change),
                cells.path(item.file, function() return look.width("changes", "files") end, 4),
            })
        end,
        title = function() return "Changes" end,
        note = function() return "" end,
        message = function()
            if #changes.rows() == 0 then return "Nothing to commit", "The work tree is clean." end
        end,
    },
    diff {
        view = "changes", diff = changes.diff, source = changes.status, file = currentFile,
        which = function()
            local item = changes.cursor.item()
            if not item or item.change == "untracked" then return "" end
            return item.change == "conflicted" and "conflict" or item.staged and "staged" or "not staged"
        end,
    },
}
