-- A diff that follows the selected file.
local cells = require "lib.cells"
local cursor = require "lib.cursor"
local diff_place = require "lib.diff_place"
local loader = require "lib.loader"

local KEPT = 20 -- columns of the longest line that stay on the screen when the lines are moved sideways

local M = { MOVING = 100 } -- ms: what is passed over quickly isn't asked for

function M.isChange(line) return line.kind == "added" or line.kind == "deleted" end

-- About how many columns a line takes, and not less.
local function columnsOf(text)
    local _, tabs = text:gsub("\t", "")
    return cells.width(text) + tabs * (cells.TAB - 1)
end

-- How many columns the longest line takes; the highest line number; and up to each line, how many are added or deleted.
local function measure(lines)
    local longest, highest, changed = 0, 0, { [0] = 0 }
    for i, line in ipairs(lines) do
        longest = math.max(longest, columnsOf(line.text))
        highest = math.max(highest, line.oldLine or 0, line.newLine or 0)
        changed[i] = changed[i - 1] + (M.isChange(line) and 1 or 0)
    end
    return longest, highest, changed
end

---@class DiffOptions
---@field key fun(): string?  as a loader's
---@field ask fun(): any
---@field picks? boolean  lines can be picked from it: the cursor is on a line then, else it moves the view

---@class Diff: Loader
---@field cursor RowCursor  without `picks` only a Cursor
---@field longest integer  columns of the longest line
---@field highest integer  line number
---@field column integer  how far the lines are moved to the left
---@field marking Marking
---@field lines fun(): table[]
---@field isCurrent fun(): boolean  the lines are those of what is selected now, not of what was before
---@field changes fun(first?: integer, last?: integer): integer  how many lines are added or deleted, in all or of these
---@field nextChange fun(index: integer, by: integer): integer?  the next such line, with `by` -1 the one before `index`

---@param o DiffOptions
---@return Diff
function M.new(o)
    local lines, changed = {}, { [0] = 0 }
    local d ---@type Diff
    d = loader.new({
        key = o.key, ask = o.ask, wait = function() return M.MOVING end,
        done = function(diff, again, old)
            if again and diff.stamp ~= "" and diff.stamp == old.stamp then return end
            local before = lines
            lines = diff.lines
            d.longest, d.highest, changed = measure(lines)
            if diff.truncated then
                local note = ("The diff goes on: these are its first %d lines."):format(#lines)
                lines[#lines + 1] = { kind = "note", text = note }
            end
            if again then
                if o.picks then diff_place.stay(d, before) end
                return
            end
            d.column = 0
            if o.picks then diff_place.start(d) else d.cursor.first() end
        end,
    }) --[[@as Diff]]
    function d.lines() return lines end
    d.cursor = o.picks and cursor.row(d.lines) or cursor.view(function() return #lines end) --[[@as RowCursor]]
    d.longest, d.highest, d.column, d.marking = 0, 0, 0, {}

    function d.isCurrent() return d.value ~= nil and d.valueKey == o.key() end

    function d.changes(first, last)
        local most = #changed
        return changed[math.min(most, last or most)] - changed[math.min(most, (first or 1) - 1)]
    end

    function d.nextChange(index, by)
        for i = index + by, by > 0 and #lines or 1, by do
            if M.isChange(lines[i]) then return i end
        end
    end
    return d
end

--- Moves a diff's lines sideways by `columns`.
function M.sideways(d, columns)
    d.column = math.max(0, math.min(d.longest - KEPT, d.column + columns))
end

return M
