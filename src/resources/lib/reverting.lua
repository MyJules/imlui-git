-- Reverting files in the list of changes. What they had can't be got back, so it is always asked first.
local app = require "lib.app"
local cells = require "lib.cells"
local changes = require "lib.changes"
local format = require "lib.format"
local question = require "lib.question"
local repo = require "lib.repo"
local staging = require "lib.staging"
local work = require "lib.work"

local M = {}

local NO_WAY_BACK = " This can't be undone."

local function say(text) snackbar(text, { duration = 8000 }) end

--- What r does with the selected file: a word for it, nil for nothing.
function M.verb()
    local row = changes.cursor.item()
    if not row or not row.path or row.change == "conflicted" then return nil end
    return row.change == "untracked" and "delete" or "revert"
end

local function run(plan, title)
    work.run { doing = "Reverting", ask = function() return git:revert(plan) end, failed = staging.failed(title) }
end

-- Whether a plan has nothing to do.
local function isEmpty(plan) return #plan.restored + #plan.deleted + #plan.kept == 0 end

-- Whether its answer comes too late to ask something.
local function isOver() return app.state.box ~= "" or app.state.view ~= "changes" end

-- What is lost of the file in `row`, as sentences.
local function lossOf(row, plan)
    local folder = row.path:sub(-1) == "/"
    if row.change == "untracked" then
        if not folder then return "It isn't tracked, so git has no copy of it." end
        return ("%s in it %s deleted. Git has no copy, as they aren't tracked. Ignored files stay%s."):format(
            format.count(#plan.deleted, "file"), #plan.deleted == 1 and "is" or "are",
            #plan.left > 0 and ", and so do the repositories in it" or "")
    end
    if #plan.kept > 0 and #plan.restored + #plan.deleted == 0 then
        return "It is an ignored file, so it stays on the disk as it is. Only what is staged of it is undone."
    end
    local edits = plan.edited > 0 and " Its changes that aren't staged are lost too." or ""
    if row.change == "renamed" then
        return ("The rename is undone: the new file is deleted, the old one comes back as %s.%s"):format(
            row.staged and "it was committed" or "it is staged", edits)
    elseif #plan.deleted > 0 then
        return "It was added and is in no commit, so it is deleted." .. edits
    elseif row.change == "deleted" then
        return "The deleted file comes back." .. (plan.edited > 0 and " It replaces the one that is there now." or "")
    elseif row.staged then
        return "It goes back to the last commit: what is staged of it is lost." .. edits
    end
    for _, other in ipairs(changes.rows()) do
        if other.staged and other.path == row.path then
            return "Its changes that aren't staged are lost. What is staged of it stays."
        end
    end
    return "It goes back to the last commit: its changes are lost."
end

local function askAbout(row, plan)
    if isOver() then return end
    if isEmpty(plan) then
        if #plan.left == 0 then
            changes.status.stale = true
            return say("There is nothing to revert in " .. row.path .. " any more")
        end
        return say(row.path .. " is left alone: it is a submodule, another repository or behind a link")
    end
    local deletes = #plan.restored + #plan.kept == 0
    local name = cells.clean(row.path)
    if row.oldPath ~= "" and row.change == "renamed" then name = cells.clean(row.oldPath) .. " \u{2192} " .. name end
    local merge = row.staged and repo.isMerging() and " What the merge brought to it is lost as well." or ""
    question.ask {
        title = deletes and (row.path:sub(-1) == "/" and "Delete the folder?" or "Delete the file?") or "Revert the file?",
        text = ("%s\n\n%s%s%s"):format(name, lossOf(row, plan), merge,
            row.change == "deleted" and plan.edited == 0 and "" or NO_WAY_BACK),
        answers = { { text = deletes and "Delete" or "Revert", run = function()
            if work.isTaken() then return end
            staging.goOn(row)
            run(plan, "Git couldn't revert " .. row.path)
        end } },
    }
end

--- Puts the selected file back, if that is meant: a staged one as it was committed, another as it is staged.
function M.file()
    local row = changes.cursor.item()
    if not row or not row.path or staging.isMoving(row) or work.isTaken() then return end
    if row.change == "conflicted" then
        return say(("%s is in conflict: resolve it%s"):format(row.path,
            repo.isMerging() and ", or abort the merge with x" or " in an editor, then mark it with Space"))
    end
    git:revertPlan(staging.pathsOf(row), row.staged):next(function(plan) askAbout(row, plan) end,
        function(text) say(tostring(text)) end)
end

local function isStaged(row) return row.staged end
local function isNotStaged(row) return not row.staged and row.change ~= "conflicted" end

-- The rows for which `is(row)`, and all their paths.
local function rowsThat(is)
    local rows, paths = {}, {}
    for _, row in ipairs(changes.rows()) do
        if row.path and is(row) then
            rows[#rows + 1] = row
            table.move(staging.pathsOf(row), 1, 2, #paths + 1, paths)
        end
    end
    return rows, paths
end

-- A sentence about `n` things: `one`, or `many` with the number in it; "" about none.
local function about(n, one, many) return n == 0 and "" or n == 1 and one .. " " or many:format(n) .. " " end

local function askAboutAll(rows, plan)
    local text
    if plan.staged then
        local deleted = {}
        for _, path in ipairs(plan.deleted) do deleted[path] = true end
        local gone = #plan.deleted
        for _, row in ipairs(rows) do -- a rename is two paths, and one file
            if row.change == "renamed" and deleted[row.path] then gone = gone - 1 end
        end
        text = about(#plan.restored + #plan.kept + gone, "1 file goes back to the last commit: what is staged of it is lost.",
                "%d files go back to the last commit: what is staged of them is lost.")
            .. about(gone, "1 was added and is in no commit: it is deleted.",
                "%d were added and are in no commit: they are deleted.")
            .. about(#plan.kept, "1 is ignored and stays on the disk.", "%d are ignored and stay on the disk.")
            .. about(plan.edited, "1 has changes that aren't staged, which are lost too.",
                "%d have changes that aren't staged, which are lost too.")
            .. (repo.isMerging() and "What the merge brought to them is lost as well. " or "")
    else
        text = about(#plan.restored, "1 file loses its changes that aren't staged.",
                "%d files lose their changes that aren't staged.")
            .. about(#plan.deleted, "1 untracked file is deleted: git has no copy of it.",
                "%d untracked files are deleted: git has no copy of them.")
            .. (changes.count("Staged") > 0 and "What is staged stays. " or "")
    end
    local conflicts = changes.count("Conflicts")
    text = text .. about(conflicts, "The file in conflict stays as it is.", "The %d files in conflict stay as they are.")
        .. about(#plan.left, "1 submodule or other repository is left alone.",
            "%d submodules or other repositories are left alone.")
    question.ask {
        title = plan.staged and "Revert all that is staged?" or "Revert all that isn't staged?",
        text = text:sub(1, -2) .. NO_WAY_BACK,
        answers = { { text = "Revert all", run = function()
            if not work.isTaken() then run(plan, "Git couldn't revert the files") end
        end } },
    }
end

--- What Shift+R does: a word for it, nil for nothing.
function M.allVerb()
    return (#rowsThat(isNotStaged) > 0 or #rowsThat(isStaged) > 0) and "revert all" or nil
end

--- Puts back all that isn't staged or, when there is no such thing, all that is; if that is meant.
M.all = async(function()
    if work.isTaken() then return end
    if work.doing() ~= "" then return say(work.doing() .. ": wait for it") end
    if changes.status.stale or changes.status.pending then return end -- the rows aren't what is there now
    local left = 0
    for _, is in ipairs { isNotStaged, isStaged } do
        local rows, paths = rowsThat(is)
        if #rows > 0 then
            local ok, answer = pcall(await, git:revertPlan(paths, is == isStaged))
            if isOver() then return end
            if not ok then return say(tostring(answer)) end
            if not isEmpty(answer) then return askAboutAll(rows, answer) end
            left = left + #answer.left
        end
    end
    if left > 0 then return say "Only submodules and other repositories are changed: they are left alone" end
    if changes.count("Conflicts") > 0 then 
        say("Only files in conflict are left: resolve them" .. (repo.isMerging() and ", or abort the merge with x" or ""))
    end
end)

return M
