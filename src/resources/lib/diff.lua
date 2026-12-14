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
    return #text + tabs * (cells.TAB - 1)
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

--- o.key, o.ask: a loader's. o.picks: whether lines can be picked from it: then the cursor is on a line, else it moves
--- the view. The diff has the loader's fields and the ones below.
function M.new(o)
    local lines, changed = {}, { [0] = 0 }
    local d
    d = loader.new {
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
    }
    function d.lines() return lines end
    d.cursor = o.picks and cursor.row(d.lines) or cursor.view(function() return #lines end)
    d.longest = 0  -- columns of the longest line
    d.highest = 0  -- line number
    d.column = 0   -- how far the lines are moved to the left
    d.marking = {} -- lib/diff_place.lua

    --- Whether the lines are those of what is selected now, not of what was before.
    function d.isCurrent() return d.value ~= nil and d.valueKey == o.key() end

    --- How many added and deleted lines there are from `first` to `last`, or in all.
    function d.changes(first, last)
        local most = #changed
        return changed[math.min(most, last or most)] - changed[math.min(most, (first or 1) - 1)]
    end

    --- The place of the next added or deleted line after `index`, or with `by` -1 before it; nil for none.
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
