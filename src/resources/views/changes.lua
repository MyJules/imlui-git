-- The work tree: the changed files in groups, and the selected one's diff.
local changes = require "lib.changes"
local look = require "lib.look"
local picking = require "lib.picking"
local repo = require "lib.repo"
local work = require "lib.work"
local diff = require "views.diff"
local pane = require "views.pane"
local pieces = require "views.pieces"
local row = require "views.row"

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
                local info = repo.info.value
                if not info.paused then
                    return ("Changes, in a rebase: commit %d of %d"):format(info.step, info.steps)
                end
                -- Where its list says so: after a commit, which `edit` stops at once it is made.
                if info.step == 0 then return ("Changes, in a rebase: stopped before 1 of %d"):format(info.steps) end
                return ("Changes, in a rebase: stopped after %d of %d"):format(info.step, info.steps)
            end
            if repo.isMerging() then return "Changes, in a merge" end
            local other = repo.underWay()
            if other == "am" then return "Changes, in `git am`" end
            if other == "bisect" then return "Changes, in a bisect" end
            return other and "Changes, in a " .. other or "Changes"
        end,
        note = function() return work.doing() ~= "" and not work.isTalking() and work.doing() .. "..." or "" end,
        message = function()
            if #changes.rows() > 0 then return nil end
            if repo.isMerging() then return "The merge changes no files", "c commits it." end
            if repo.isRebasing() then return "Nothing is changed", "c continues the rebase." end
            local other = repo.underWay()
            if other and other ~= "bisect" then
                return "Nothing is changed", ("`git %s --continue` in a terminal goes on."):format(other)
            end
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
