-- Reverting files in the list of changes. What they had can't be got back, so it is always asked first, and the
-- question says what git:revertPlan() found: the list may be older.
local app = require "lib.app"
local box = require "lib.box"
local cells = require "lib.cells"
local changes = require "lib.changes"
local look = require "lib.look"
local question = require "lib.question"
local repo = require "lib.repo"
local staging = require "lib.staging"
local tell = require "lib.tell"
local work = require "lib.work"

local M = {}

--- What r does with the selected file: a word for it, nil for nothing.
function M.verb()
    local row = changes.cursor.item()
    if not row or not row.path or row.change == "conflicted" then return nil end
    return row.change == "untracked" and "delete" or "revert"
end

--- What Shift+R does: a word for it, nil for nothing.
function M.allVerb()
    for _, row in ipairs(changes.rows()) do
        if row.path and row.change ~= "conflicted" then return "revert all" end
    end
end

-- A plan's files by what happens to them: { restore, delete, unstage, leave }, and how many have something done.
local function sorted(plan)
    local by, count = { restore = {}, delete = {}, unstage = {}, leave = {} }, 0
    for _, file in ipairs(plan.files) do
        table.insert(by[file.way], file)
        if file.way ~= "leave" then count = count + 1 end
    end
    return by, count
end

-- "Left alone: a (a submodule), b (in conflict) and 3 more.", "" for none.
local function leftText(left)
    if #left == 0 then return "" end
    local names = {}
    for i = 1, math.min(2, #left) do names[i] = ("%s (%s)"):format(cells.clean(left[i].path), left[i].why) end
    local more = #left > 2 and (" and %d more"):format(#left - 2) or ""
    return (" Left alone: %s%s."):format(table.concat(names, ", "), more)
end

-- What happens to a file, as a sentence about `it`.
local function lossOf(file, it, staged)
    local text
    if file.way == "unstage" then
        text = file.there and "%s is ignored, so it stays on the disk and is only unstaged."
            or "%s isn't on the disk, so it is only unstaged."
    elseif file.way == "delete" then
        if not staged then return it .. " is deleted: git has no copy of it." end
        text = "%s isn't in the last commit, so it is deleted" .. (file.both and ", with what isn't staged." or ".")
    elseif not file.there then
        text = not staged and file.both and "%s comes back as it is staged." or "%s comes back as it was committed."
    elseif not staged then
        text = file.both and "%s loses the changes that aren't staged. What is staged of it stays."
            or "%s goes back to the last commit and loses its changes."
    elseif file.change == "deleted" then
        text = "%s comes back as it was committed, and replaces the file that is there now."
    else
        text = "%s goes back to the last commit: what is staged of it is lost"
            .. (file.both and ", and what isn't staged too." or ".")
    end
    return text:format(it)
end

-- A sentence about `n` things: `one`, or `many` with the number in it; "" about none.
local function about(n, one, many) return n == 0 and "" or " " .. (n == 1 and one or many:format(n)) end

local function count(files, is)
    local n = 0
    for _, file in ipairs(files) do if is(file) then n = n + 1 end end
    return n
end
local function isThere(file) return file.there end
local function isBoth(file) return file.both end

-- The end of a question: what else is lost, or isn't.
local function ending(by, staged, left)
    local loses = #by.delete + count(by.restore, isThere) > 0
    return (staged and repo.isMerging() and " What the merge brought is lost as well." or "") .. leftText(left)
        .. (loses and " This can't be undone." or "")
end

-- q.title, q.text, q.answer: as question.confirm()'s; q.before(): what to do first; q.failure: the title of what git
-- says.
local function ask(plan, q)
    question.ask {
        title = q.title, text = q.text,
        answers = { { text = q.answer, run = function()
            if work.isTaken() then return end
            if q.before then q.before() end
            work.run {
                doing = "Reverting", ask = function() return git:revert(plan) end,
                failed = staging.failed(q.failure),
            }
        end } },
    }
end

-- Whether its answer comes too late to ask something.
local function isOver() return box.isAnyOpen() or app.state.view ~= "changes" end

local function askAbout(row, plan)
    local by, n = sorted(plan)
    if n == 0 then
        changes.status.stale = true
        local nothing = ("There is nothing to revert in %s any more"):format(row.path)
        return tell.why(#by.leave > 0 and leftText(by.leave):sub(2) or nothing)
    end
    local isFolder = row.path:sub(-1) == "/"
    -- Cut, so that what the question warns of has room.
    local function short(path) return cells.lastPart(cells.clean(path), look.boxRoom() - 2) end
    local name, text = short(row.path), ""
    if isFolder then
        text = about(#by.delete, "1 file in it is deleted: git has no copy of it.",
            "%d files in it are deleted: git has no copy of them.") .. " Ignored files stay."
    elseif #plan.files == 1 then
        text = " " .. lossOf(plan.files[1], "It", plan.staged)
    else -- a rename
        name = short(row.oldPath) .. " \u{2192} " .. name
        for _, file in ipairs(plan.files) do
            if file.way ~= "leave" then
                local it = file.path == row.path and "The new file" or "The old one"
                text = text .. " " .. lossOf(file, it, plan.staged)
            end
        end
    end
    local deletes = #by.delete == n
    ask(plan, {
        title = not deletes and "Revert the file?" or isFolder and "Delete the folder?" or "Delete the file?",
        text = name .. "\n\n" .. (text .. ending(by, plan.staged, by.leave)):sub(2),
        answer = deletes and "Delete" or "Revert",
        before = function() staging.goOn(row) end,
        failure = "Git couldn't revert all of " .. row.path,
    })
end

--- Puts the selected file back, if that is meant: a staged one as it was committed, another as it is staged.
function M.file()
    local row = changes.cursor.item()
    if not row or not row.path or staging.isMoving(row) or work.isTaken() then return end
    if row.change == "conflicted" then
        local way = " in an editor, then mark it with Space"
        if repo.isMerging() or repo.isRebasing() then
            way = (", or abort the %s with x"):format(repo.isMerging() and "merge" or "rebase")
        end
        return tell.why(("%s is in conflict: resolve it%s"):format(row.path, way))
    end
    local function selectedKey() return (changes.cursor.item() or {}).key or "" end
    question.after(git:revertPlan(staging.pathsOf(row), row.staged), selectedKey, function(plan)
        askAbout(row, plan)
    end)
end

-- `renamed`: the new names of renames, each of which is one file for the user.
local function askAboutAll(plan, left, renamed)
    local by, n = sorted(plan)
    local text
    if plan.staged then
        local done = {}
        for _, file in ipairs(plan.files) do done[file.path] = file.way ~= "leave" end
        for new, old in pairs(renamed) do
            if done[new] and done[old] then n = n - 1 end
        end
        local added = count(by.delete, function(file) return not renamed[file.path] end)
        text = about(n, "1 file goes back to the last commit: what is staged of it is lost.",
                "%d files go back to the last commit: what is staged of them is lost.")
            .. about(added, "1 of them isn't in it and is deleted.", "%d of them aren't in it and are deleted.")
            .. about(count(by.restore, isBoth) + count(by.delete, isBoth),
                "1 of them has changes that aren't staged, which are lost too.",
                "%d of them have changes that aren't staged, which are lost too.")
            .. about(count(by.unstage, isThere), "1 of them is ignored and stays on the disk.",
                "%d of them are ignored and stay on the disk.")
    else
        local edited = count(by.restore, isThere)
        text = about(edited, "1 file loses its changes that aren't staged.",
                "%d files lose their changes that aren't staged.")
            .. about(#by.restore - edited, "1 deleted file comes back.", "%d deleted files come back.")
            .. about(#by.delete, "1 untracked file is deleted: git has no copy of it.",
                "%d untracked files are deleted: git has no copy of them.")
            .. about(#by.unstage, "1 file that was only named to git is forgotten by it.",
                "%d files that were only named to git are forgotten by it.")
            .. (changes.count("Staged") > 0 and " What is staged stays." or "")
    end
    ask(plan, {
        title = plan.staged and "Revert all that is staged?" or "Revert all that isn't staged?",
        text = (text .. ending(by, plan.staged, left)):sub(2),
        answer = "Revert all", failure = "Git couldn't revert all the files",
    })
end

-- Shift+R was pressed while the files were read again: it is done once they are there, unless they can't be read or
-- something else was done meanwhile. work.begun() of then, nil when it wasn't pressed.
local waits
local function waitForFiles()
    if not waits then return end
    if changes.status.stale or changes.status.pending then return setTimeout(waitForFiles, 100) end
    waits = nil -- they weren't read: what arrives later wasn't waited for
end
--- Puts back all that isn't staged or, when there is no such thing, all that is; if that is meant.
M.all = async(function()
    if work.isTaken() then return end
    if work.doing() ~= "" then return tell.why(work.doing() .. ": wait for it") end
    if changes.status.stale or changes.status.pending then -- the rows aren't what is there now
        waits = work.begun()
        setTimeout(waitForFiles, 100)
        return
    end
    local left = {}
    for _, staged in ipairs { false, true } do
        local paths, renamed = {}, {}
        for _, row in ipairs(changes.rows()) do
            if row.path and row.staged == staged then
                table.move(staging.pathsOf(row), 1, 2, #paths + 1, paths)
                if row.change == "renamed" then renamed[row.path] = row.oldPath end
            end
        end
        if #paths > 0 then
            local ok, plan = pcall(await, git:revertPlan(paths, staged))
            if isOver() then return end
            if not ok then return tell.why(tostring(plan)) end
            local by, n = sorted(plan)
            table.move(by.leave, 1, #by.leave, #left + 1, left)
            if n > 0 then return askAboutAll(plan, left, renamed) end
        end
    end
    if #left > 0 then tell.why("Nothing to revert." .. leftText(left)) end
end)
changes.onArrived(function()
    local waited = waits
    waits = nil
    if waited == work.begun() and not isOver() then M.all() end
end)

return M
