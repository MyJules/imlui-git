-- The work tree: the changed files in groups, and the selected one's diff.
local pieces = require "views.pieces"
local changes = require "lib.changes"
local diff = require "views.diff"
local look = require "lib.look"
local pane = require "views.pane"
local picking = require "lib.picking"
local repo = require "lib.repo"
local row = require "views.row"
local work = require "lib.work"

local files = { view = "changes", part = "files", cursor = changes.cursor }

return {
    pane {
        view = "changes", part = "files", cursor = changes.cursor, loader = changes.status, itemHeight = look.ROW,
        model = changes.rows,
        delegate = function(item, index)
            if item.header then return pieces.heading(item) end
            return row(files, index, {
                pieces.change(item.change),
                pieces.path(item, function() return look.width("changes", "files") end, 4),
            })
        end,
        title = function()
            if repo.isRebasing() then
                return ("Changes, in a rebase: commit %d of %d"):format(repo.info.value.step, repo.info.value.steps)
            end
            return repo.isMerging() and "Changes, in a merge" or "Changes"
        end,
        note = function() return work.doing() ~= "" and not work.isTalking() and work.doing() .. "..." or "" end,
        message = function()
            if #changes.rows() > 0 then return nil end
            if repo.isMerging() then return "The merge changes no files", "c commits it." end
            if repo.isRebasing() then return "Nothing is changed", "c continues the rebase." end
            return "Nothing to commit", "The work tree is clean."
        end,
    },
    diff {
        view = "changes", diff = changes.diff, source = changes.status, file = changes.cursor.item,
        mark = picking.mark,
        which = function()
            local item = changes.cursor.item()
            if not item or item.change == "untracked" then return "" end
            return item.change == "conflicted" and "conflict" or item.staged and "staged" or "not staged"
        end,
    },
}
