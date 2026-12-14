-- What the arrows move in a list: its current row, or, in text that is only read, the view.
local look = require "lib.look"

local UNSEEN = 10 -- rows: a guess for a list that isn't on the screen yet

local M = {}

local function rowsIn(list)
    local rect = list and rectOf(list)
    return rect and rect.height // look.ROW or UNSEEN
end

--- A list's current row. `items()` gives the rows; `.header` ones are passed over.
function M.row(items)
    local c = { index = 1 } -- list: the ListView, which its view sets

    function c.item() return items()[c.index] end

    function c.reveal()
        local top = c.index
        while top > 1 and items()[top - 1].header do top = top - 1 end
        if c.list then c.list:positionViewAtIndex(top == 1 and 1 or c.index, "contain") end
    end

    --- To row `index`, or the next one there is to be on.
    function c.to(index)
        local all = items()
        local way = index < c.index and -1 or 1
        index = math.max(1, math.min(#all, index))
        local at = index
        while all[at] and all[at].header do at = at + way end
        if not all[at] then
            at = index
            while all[at] and all[at].header do at = at - way end
        end
        c.index = all[at] and at or 1
        c.reveal()
    end

    function c.move(by) c.to(c.index + by) end
    --- How many rows show at once.
    function c.rows() return rowsIn(c.list) end
    function c.page(by) c.move(by * math.max(1, c.rows() - 1)) end
    function c.first() c.to(1) end
    function c.last() c.to(#items()) end

    --- To the row for which `is(row)`, else to row `otherwise`.
    function c.find(is, otherwise)
        for i, item in ipairs(items()) do
            if is(item) then return c.to(i) end
        end
        c.to(otherwise)
    end
    return c
end

--- The view of a text of `count()` lines.
function M.view(count)
    local c = {}
    local function to(line)
        if c.list then c.list:positionViewAtIndex(math.max(1, math.min(count(), line)), "beginning") end
    end
    function c.reveal() end
    function c.move(by) to(math.max(1, c.list.firstVisibleIndex) + by) end
    function c.page(by) c.move(by * math.max(1, rowsIn(c.list) - 1)) end
    function c.first() to(1) end
    function c.last() c.list:positionViewAtEnd() end
    return c
end

return M
