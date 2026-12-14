-- A diff that follows the selected file.
local cells = require "lib.cells"
local cursor = require "lib.cursor"
local line_match = require "lib.line_match"
local loader = require "lib.loader"
local tell = require "lib.tell"

local M = { MOVING = 100 } -- ms: what is passed over quickly isn't asked for

-- About how many columns a line takes, and not less.
local function columns(text)
    local _, tabs = text:gsub("\t", "")
    return #text + tabs * (cells.TAB - 1)
end

function M.isChange(line) return line.kind == "added" or line.kind == "deleted" end

--- o.key, o.ask: a loader's. The diff has the loader's fields and `lines()`, `longest` (columns), `highest` (line number)
--- and the `cursor` that moves its view. With o.picks that one is on a line, as lines can be picked from the diff
--- (lib/picking.lua); then there are `markedFrom`, where the marking of lines began, `unmarkedAt`, where the cursor was when the
--- marked lines had changed, and `goOnAt`, where a pick goes on.
function M.new(o)
    local lines = {}
    local changed = {} -- up to each line, how many are added or deleted ones
    local d

    -- The first change is what one comes for: the view is at the top, if that shows it there.
    local function start()
        d.markedFrom, d.unmarkedAt, d.goOnAt = nil, nil, nil
        d.cursor.first()
        local first = d.nextChange(0, 1)
        if not first then return end
        d.cursor.index = first
        local top = first <= d.cursor.rows()
        if d.cursor.list then d.cursor.list:positionViewAtIndex(top and 1 or first, top and "beginning" or "center") end
    end

    -- Where the marking began in another reading, nil when the marked lines aren't all there as they were.
    local function markedIn(before, to)
        local from, cursorAt = d.markedFrom, d.cursor.index
        local first, last = math.min(from, cursorAt), math.max(from, cursorAt)
        local now = to(first)
        for i = first, last do
            local was, is = before[i], lines[now + i - first]
            if not is or is.kind ~= was.kind or is.text ~= was.text then return nil end
        end
        return now + from - first, now + cursorAt - first
    end

    -- In another reading of the same diff: the cursor stays on its line, and that where it is on the screen.
    local function stay(before)
        if #before == 0 then return start() end
        local to, same = line_match(before, lines)
        if same then return end
        d.goOnAt = d.goOnAt and to(d.goOnAt)
        local c = d.cursor
        local marked, cursorAt
        if d.markedFrom then
            marked, cursorAt = markedIn(before, to)
            if not marked then tell.why("The marked lines have changed: mark them again") end
        end
        -- Space would take the block at the cursor then, which isn't what was marked: not before the cursor moves.
        local unmarked = d.unmarkedAt == c.index or d.markedFrom and not marked
        d.markedFrom = marked
        local top = math.max(1, c.list and c.list.firstVisibleIndex or 1)
        local shows = c.index >= top and c.index < top + c.rows()
        cursorAt = cursorAt or to(c.index)
        local newTop = shows and cursorAt - (c.index - top) or to(top)
        c.index = cursorAt
        d.unmarkedAt = unmarked and cursorAt or nil
        if c.list and newTop ~= top then c.list:positionViewAtIndex(math.max(1, newTop), "beginning") end
    end

    d = loader.new {
        key = o.key, ask = o.ask, wait = function() return M.MOVING end,
        done = function(diff, again, old)
            if again and diff.stamp ~= "" and diff.stamp == old.stamp then return end
            local before = lines
            lines, d.longest, d.highest = diff.lines, 0, 0
            changed = { [0] = 0 }
            for i, line in ipairs(lines) do
                changed[i] = changed[i - 1] + (M.isChange(line) and 1 or 0)
                d.longest = math.max(d.longest, columns(line.text))
                d.highest = math.max(d.highest, line.oldLine or 0, line.newLine or 0)
            end
            if diff.truncated then
                lines[#lines + 1] = { kind = "note", text = ("The diff goes on: these are its first %d lines."):format(#lines) }
            end
            if again then
                if o.picks then stay(before) end
                return
            end
            d.column = 0
            if o.picks then start() else d.cursor.first() end
        end,
    }
    d.column = 0 -- how far its lines are moved to the left
    function d.lines() return lines end
    d.cursor = o.picks and cursor.row(d.lines) or cursor.view(function() return #lines end)

    --- Whether the lines are those of what is selected now, not of what was before.
    function d.isCurrent() return d.value ~= nil and d.valueKey == o.key() end

    --- How many added and deleted lines there are from `first` to `last`, or in all.
    function d.changes(first, last)
        if #changed == 0 then return 0 end
        return changed[math.min(#changed, last or #changed)] - changed[math.min(#changed, (first or 1) - 1)]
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
    d.column = math.max(0, math.min(math.max(0, (d.longest or 0) - 20), d.column + columns))
end

return M
