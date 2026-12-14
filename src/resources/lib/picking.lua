-- Staging and unstaging parts of a file, from its diff in the Changes view: the block of changed lines at the cursor,
-- the hunk around it, or the lines that were marked.
local app = require "lib.app"
local changes = require "lib.changes"
local diff = require "lib.diff"
local staging = require "lib.staging"
local work = require "lib.work"

local s = app.state
local isChange = diff.isChange
local d = changes.diff
local M = {}

local function inDiff() return s.view == "changes" and s.changes == "diff" end

--- Whether lines are being marked in the diff that has the keys.
function M.isMarking() return inDiff() and d.marking.from ~= nil end
function M.endMarking() d.marking.from = nil end

-- Why Space takes the whole file, nil when it doesn't.
local function whole()
    if changes.cursor.item().change == "conflicted" then
        return "This file is in conflict: it is only marked as resolved as a whole"
    end
    if d.changes() == 0 then return "There are no lines to mark" end
    return d.value.stamp == "" and "Lines of this file can't be picked, only all of it" or nil
end

-- From line `at` up or down while `goesOn(line)`: the last one for which `counts(line)`.
local function reach(lines, at, by, goesOn, counts)
    local last = at
    for i = at + by, by > 0 and #lines or 1, by do
        if not goesOn(lines[i]) then break end
        if counts(lines[i]) then last = i end
    end
    return last
end

-- "No newline at end of file" between a deleted line and the one in its place doesn't part them.
local function isInBlock(line) return isChange(line) or line.kind == "note" end
local function isInHunk(line) return line.kind ~= "hunk" end
local function any() return true end

local found = {} -- the last one: asked for on every frame, and it may be thousands of lines
-- What is around line `at`: { word, first, last }, nil for nothing.
local function around(lines, at)
    local line = lines[at]
    if not line or line.kind == "note" then return nil end
    local word = isChange(line) and "block" or "hunk"
    if found.lines == lines and found.word == word and found.first <= at and at <= found.last then return found end
    found = { lines = lines, word = word }
    if word == "block" then
        found.first, found.last = reach(lines, at, -1, isInBlock, isChange), reach(lines, at, 1, isInBlock, isChange)
    else
        found.first = line.kind == "hunk" and at or reach(lines, at, -1, isInHunk, any)
        found.last = reach(lines, at, 1, isInHunk, any)
    end
    return found
end

-- The lines whose changes Space takes: a word for them, the first and the last one; nil for none.
local function picked()
    if not d.isCurrent() or whole() then return nil end
    local marking, at = d.marking, d.cursor.index
    if marking.from or at ~= marking.lostAt then marking.lostAt = nil end
    if marking.lostAt then return nil end
    local word, first, last
    if marking.from then
        word, first, last = "lines", math.min(marking.from, at), math.max(marking.from, at)
    else
        local part = around(d.lines(), at)
        if not part then return nil end
        word, first, last = part.word, part.first, part.last
    end
    if d.changes(first, last) > 0 then return word, first, last end
end

--- What is at the left of line `index`: a bar when Space takes it, a thin one when it is only among the marked ones.
function M.mark(index)
    if not inDiff() or not d.isCurrent() then return " " end
    if isChange(d.lines()[index]) then
        local word, first, last = picked()
        if word and first <= index and index <= last then return "\u{2590}" end
        if not word and whole() and changes.cursor.item().change ~= "conflicted" then return "\u{2590}" end
    end
    local from, to = d.marking.from, d.cursor.index
    return from and math.min(from, to) <= index and index <= math.max(from, to) and "\u{2502}" or " "
end

local said
--- What Space does now: a word for it, nil for nothing.
function M.verb()
    local verb = staging.verb()
    if not inDiff() or not verb then return verb end
    -- For a moment the diff is still the one before: the line of keys keeps still.
    if not d.isCurrent() then return d.shows() and said or nil end
    if whole() then
        said = verb .. (verb:find("stage") and " file" or "")
    else
        local word = picked()
        said = word and verb .. " " .. word or nil
    end
    return said
end

local going = false
-- Whether the last pick isn't done yet, or the diff wasn't read again since. Git takes lines only from a diff that is
-- still right, so the next ones have to wait for that.
local function isGoing()
    if going and work.doing() == "" and not d.stale and not d.pending then going = false end
    return going
end

local function pick(row, first, last)
    local places = {}
    for i = first, last do
        if isChange(d.lines()[i]) then places[#places + 1] = i end
    end
    local stamp, all = d.value.stamp, #places == d.changes() and not d.value.truncated
    d.marking.goOnAt = d.nextChange(last, 1) or d.nextChange(first, -1)
    local wasAt, marked = d.cursor.index, d.marking.from
    going = true
    work.run {
        doing = row.staged and "Unstaging" or "Staging",
        ask = function()
            if row.staged then return git:unstageLines(row.path, stamp, places) end
            return git:stageLines(row.path, stamp, places)
        end,
        done = function()
            d.stale = true
            local now, at = changes.cursor.item(), d.marking.goOnAt
            d.marking.goOnAt = nil
            if not now or now.path ~= row.path or now.staged ~= row.staged then return end -- another one was selected
            -- The user may have gone on to other lines meanwhile, and marked some.
            local stayed = d.cursor.index == wasAt and d.marking.from == marked
            if stayed then d.marking.from = nil elseif not all then return end
            if all then staging.goOn(now) elseif at then d.cursor.to(at) end
        end,
        failed = function(text)
            d.stale, d.marking.goOnAt = true, nil
            staging.failed(("Git couldn't %s lines of %s"):format(row.staged and "unstage" or "stage", row.path))(text)
        end,
        dropped = function()
            d.marking.goOnAt = nil
            staging.dropped()
        end,
    }
end

--- What Space does: in the diff with a part of the file, else with the file.
function M.toggle()
    if not inDiff() then return staging.toggle() end
    local row = changes.cursor.item()
    if not staging.verb() or not d.isCurrent() or work.isTaken() or isGoing() or staging.isMoving(row) then return end
    if whole() then return staging.toggle() end
    local word, first, last = picked()
    if word then
        pick(row, first, last)
    elseif d.marking.from then
        snackbar "None of the marked lines is added or deleted"
    end
end

--- Whether lines can be marked now.
function M.canMark() return inDiff() and staging.verb() ~= nil and d.isCurrent() and not whole() end

--- Starts marking lines at the cursor, or ends it.
function M.toggleMarking()
    if d.marking.from then return M.endMarking() end
    if not inDiff() or not staging.verb() or not d.isCurrent() then return end
    local why = whole()
    if why then snackbar(why) else d.marking.from = d.cursor.index end
end

return M
