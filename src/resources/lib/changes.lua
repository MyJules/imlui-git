-- The work tree's changed files in groups, and the selected one's diff.
local app = require "lib.app"
local cursor = require "lib.cursor"
local diff = require "lib.diff"
local grouped = require "lib.grouped"
local loader = require "lib.loader"
local look = require "lib.look"

local M = {}

-- A file changed again after it was staged is in two of them.
local GROUPS = {
    { title = "Conflicts", alarming = true, has = function(f) return f.unstaged == "conflicted" end },
    { title = "Staged", staged = true, has = function(f) return f.staged and f.unstaged ~= "conflicted" end },
    { title = "Not staged", has = function(f)
        return f.unstaged and f.unstaged ~= "conflicted" and f.unstaged ~= "untracked"
    end },
    { title = "Untracked", has = function(f) return f.unstaged == "untracked" end },
}

local function rowOf(file, group)
    local change = group.staged and file.staged or file.unstaged
    local moved = change == "renamed" or change == "copied" -- else its other change is the rename
    return {
        path = file.path, oldPath = moved and file.oldPath or "", staged = group.staged or false, change = change,
        key = group.title .. "\0" .. file.path,
    }
end

local rows = {}
M.status = loader.new {
    key = function() return app.state.view == "changes" and "status" or nil end,
    ask = function() return git:status() end,
    done = function(files)
        local current = M.cursor.item()
        rows = grouped(files, GROUPS, rowOf)
        M.cursor.find(function(row) return current and row.key == current.key end, M.cursor.index)
    end,
}
function M.rows() return rows end
M.cursor = cursor.row(M.rows)

M.diff = diff.new {
    key = function()
        local row = look.shows("changes", "diff") and M.cursor.item()
        return row and row.key or nil
    end,
    ask = function()
        local row = M.cursor.item()
        return git:workDiff(row.path, row.staged)
    end,
}

--- Files change behind the app's back, so each visit asks again.
function M.show()
    if app.state.view ~= "changes" then M.status.stale, M.diff.stale = true, true end
    app.show("changes")
end

return M
