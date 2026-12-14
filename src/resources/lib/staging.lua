-- Staging and unstaging in the list of changes.
local app = require "lib.app"
local changes = require "lib.changes"
local problem = require "lib.problem"
local tell = require "lib.tell"
local work = require "lib.work"

local M = {}

-- The rows whose file is on its way: they still show where they were.
local moving = {}
changes.onArrived(function() moving = {} end)

--- For a job's `failed`: shows what git said.
function M.failed(title)
    return function(text)
        moving = {}
        if text:find("\n") then problem.show(title, text) else tell.why(text) end
    end
end

--- For a job's `dropped`: the files show where they were, which says enough.
function M.dropped() moving = {} end

-- The row to go on to from row `index`: the next of its section, else the one before. When there are no more to stage,
-- one of the next section.
local function nextRow(index)
    local rows = changes.rows()
    local from = rows[index]
    local function waits(i) return rows[i].path and not moving[rows[i].key] end
    local function find(first, last, by, fits)
        for i = first, last, by do
            if waits(i) and fits(rows[i]) then return i end
        end
    end
    local function inSection(row) return row.section == from.section end
    return find(index + 1, #rows, 1, inSection) or find(index - 1, 1, -1, inSection)
        or not from.staged and find(index + 1, #rows, 1, function(row) return not row.staged end)
end

--- The paths a row stands for: two of a rename.
function M.pathsOf(row)
    return { row.path, row.oldPath ~= "" and row.change == "renamed" and row.oldPath or nil }
end

--- Whether something is being done with a row's file.
function M.isMoving(row) return moving[row.key] ~= nil end

--- Marks a row's file as on its way and goes on to the next one, if it is the selected one; when there is none, back
--- from the diff to the list.
function M.goOn(row)
    moving[row.key] = true
    local current = changes.cursor.item()
    if not current or current.key ~= row.key then return end
    local to = nextRow(changes.cursor.index)
    if to then changes.cursor.to(to) else app.state.changes = "files" end
end

--- What Space does with the selected file: a word for it, nil for nothing.
function M.verb()
    local row = changes.cursor.item()
    if not row or not row.path then return nil end
    return row.staged and "unstage" or row.change == "conflicted" and "mark resolved" or "stage"
end

--- Stages the selected file, or unstages it.
function M.toggle()
    local row = changes.cursor.item()
    if not M.verb() or M.isMoving(row) or work.isTaken() then return end
    local paths = M.pathsOf(row)
    if row.change == "conflicted" then moving[row.key] = true else M.goOn(row) end -- that one may have to stay
    work.run(row.staged and {
        doing = "Unstaging", ask = function() return git:unstage(paths) end,
        failed = M.failed("Git couldn't unstage " .. row.path), dropped = M.dropped,
    } or {
        doing = "Staging", ask = function() return git:stage(paths) end,
        failed = M.failed("Git couldn't stage " .. row.path), dropped = M.dropped,
    })
end

-- In a diff "all" is its file.
local function inDiff() return app.state.changes == "diff" end

--- What a does: "stage all", "unstage all", in a diff "stage file", nil for nothing.
function M.allVerb()
    if inDiff() then
        local verb = M.verb()
        return verb and verb:find("stage") and verb .. " file" or verb
    end
    local staged
    for _, row in ipairs(changes.rows()) do
        if row.path and not row.staged and row.change ~= "conflicted" then return "stage all" end
        staged = staged or row.staged
    end
    return staged and "unstage all" or nil
end

function M.toggleAll()
    if inDiff() then return M.toggle() end
    local verb = M.allVerb()
    if verb and work.isTaken() then return end
    if verb == "stage all" then
        work.run {
            doing = "Staging", ask = function() return git:stageAll() end,
            failed = M.failed "Git couldn't stage the files", dropped = M.dropped,
        }
    elseif verb then
        work.run {
            doing = "Unstaging", ask = function() return git:unstageAll() end,
            failed = M.failed "Git couldn't unstage the files", dropped = M.dropped,
        }
    end
end

--- Whether files are on their way.
function M.isBusy() return next(moving) ~= nil or work.doing():find("taging") ~= nil end

return M
