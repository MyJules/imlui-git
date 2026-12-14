-- The place in a diff whose lines can be picked (lib/picking.lua), also once it was read again: the cursor, what shows
-- and the marked lines.
local line_match = require "lib.line_match"
local tell = require "lib.tell"

---@class Marking
---@field from? integer  the line where the marking began, nil while no lines are marked
---@field lostAt? integer  the cursor's line when the marked ones turned out to have changed, until it moves
---@field goOnAt? integer  the line the cursor goes to once what was picked is staged

local M = {}

--- To the first change, as that is what one comes for. The view is at the top, if that shows it there.
function M.start(d)
    d.marking = {}
    d.cursor.first()
    local first = d.nextChange(0, 1)
    if not first then return end
    d.cursor.index = first
    local top = first <= d.cursor.rows()
    if d.cursor.list then d.cursor.list:positionViewAtIndex(top and 1 or first, top and "beginning" or "center") end
end

-- The places of the marking's start and of the cursor in the new reading, nil when the marked lines aren't all there as
-- they were.
local function markedIn(d, before, placeOf)
    local from, to = d.marking.from, d.cursor.index
    local first, last = math.min(from, to), math.max(from, to)
    local moved = placeOf(first) - first
    for i = first, last do
        local was, is = before[i], d.lines()[i + moved]
        if not is or is.kind ~= was.kind or is.text ~= was.text then return nil end
    end
    return from + moved, to + moved
end

--- The diff was read again, its lines were `before`: the cursor stays on its line, and that where it is on the screen.
function M.stay(d, before)
    if #before == 0 then return M.start(d) end
    local placeOf, same = line_match(before, d.lines())
    if same then return end
    local cursor, marking = d.cursor, d.marking
    local from, to
    if marking.from then
        from, to = markedIn(d, before, placeOf)
        if not from then tell.why("The marked lines have changed: mark them again") end
    end
    to = to or placeOf(cursor.index)
    -- Space would take the block at the cursor then, which isn't what was marked: not before the cursor moves.
    local lost = marking.from and not from or marking.lostAt == cursor.index
    d.marking = { from = from, lostAt = lost and to or nil, goOnAt = marking.goOnAt and placeOf(marking.goOnAt) }

    local top = math.max(1, cursor.list and cursor.list.firstVisibleIndex or 1)
    local shows = cursor.index >= top and cursor.index < top + cursor.rows()
    local newTop = shows and to - (cursor.index - top) or placeOf(top)
    cursor.index = to
    if cursor.list and newTop ~= top then cursor.list:positionViewAtIndex(math.max(1, newTop), "beginning") end
end

return M
