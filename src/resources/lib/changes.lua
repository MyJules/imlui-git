-- The work tree's changed files in groups, and the selected one's diff.
local app = require "lib.app"
local cursor = require "lib.cursor"
local diff = require "lib.diff"
local grouped = require "lib.grouped"
local loader = require "lib.loader"
local look = require "lib.look"
local place = require "lib.place"
local repo = require "lib.repo"
local work = require "lib.work"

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
        key = group.title .. "\0" .. file.path, section = group.title, repository = file.repository,
    }
end

local rows = {}
local arrived = {} -- onArrived()'s
--- Calls tell() whenever the files were read again.
function M.onArrived(tell) arrived[#arrived + 1] = tell end
local function tellArrived()
    for _, tell in ipairs(arrived) do tell() end
end

local toFirst = false -- whether the cursor goes to the first file once the files are read again
M.status = loader.new {
    key = function() return app.state.view == "changes" and "status" or nil end,
    ask = function() return git:status() end,
    done = function(files)
        local current = M.cursor.item()
        rows = grouped(files, GROUPS, rowOf)
        if toFirst then
            toFirst = false
            tellArrived()
            return M.cursor.to(1)
        end
        if work.doing() == "" then tellArrived() end -- else it was asked before what is done now
        -- Not by its section: an untracked file is in another one once a part of it is staged.
        local isThere = false
        place.keep(M.cursor, function(row)
            isThere = current ~= nil and row.path == current.path and row.staged == current.staged
            return isThere
        end, M.cursor.index)
        -- The keys in its diff were meant for this file, not for the one that is in its place now.
        if current and not isThere and app.state.changes == "diff" then
            app.state.changes = "files"
            if work.doing() == "" and app.state.view == "changes" then
                local form = current.staged and "%s isn't staged any more" or "%s has no changes left to stage"
                snackbar(form:format(current.path))
            end
        end
    end,
}
function M.rows() return rows end
M.cursor = cursor.row(M.rows)

--- How many files are in a group.
function M.count(title)
    for _, row in ipairs(rows) do
        if row.header == title then return row.count end
    end
    return 0
end

--- What to do first while a conflict is left, nil without one.
function M.conflict()
    return M.count("Conflicts") > 0 and "A conflict is left: resolve it in an editor, then mark it with Space." or nil
end

M.diff = diff.new {
    picks = true,
    key = function()
        local row = look.shows("changes", "diff") and M.cursor.item()
        return row and row.path and (row.staged and "staged\0" or "\0") .. row.path or nil
    end,
    ask = function()
        local row = M.cursor.item()
        return git:workDiff(row.path, row.staged)
    end,
}

--- Reads the files again, and selects the first one then.
function M.toFirst() M.status.stale, toFirst = true, true end

--- Files change behind the app's back, so each visit asks again.
function M.show()
    if app.state.view ~= "changes" then M.status.stale, M.diff.stale, repo.info.stale = true, true, true end
    app.show("changes")
end

return M
