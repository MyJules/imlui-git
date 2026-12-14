-- The place in a list whose rows were read again.
local look = require "lib.look"

local M = {}

--- A cursor's find(). What shows stays in its place, also when it was scrolled away from the current row; only at the top
--- the new rows come into view.
function M.keep(cursor, is, otherwise)
    local list, was = cursor.list, cursor.index
    local rect = list and rectOf(list) -- nil: it isn't on the screen
    cursor.find(is, otherwise)
    if not rect then return end
    local first = math.max(1, list.firstVisibleIndex)
    local inSight = was >= first and was < first + rect.height // look.ROW
    if first == 1 and inSight then return end
    list:positionViewAtIndex(first == 1 and 1 or math.max(1, first + cursor.index - was), "beginning")
end

return M
