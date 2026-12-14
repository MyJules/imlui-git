-- The help: every key and what it does, in a box. lib/keys.lua fills it.
local app = require "lib.app"
local box = require "lib.box"
local cells = require "lib.cells"
local cursor = require "lib.cursor"
local look = require "lib.look"

local KEYS_WIDTH = 16 -- columns
local FIXED = 7 -- rows of the box beside the lines
local SCROLL_BAR = 1 -- a line as wide as the list would be cut, and cost it a row for a bar of its own

local M = { parts = {} } -- as lib/keys.lua has them

function M.show()
    app.state.searching = false
    box.open "help"
end
function M.close() box.close "help" end

local rows, columns
--- The help's lines: { title }, { key, what } or, between two parts, {}.
function M.rows()
    local room = look.boxRoom() - KEYS_WIDTH - SCROLL_BAR
    if room == columns then return rows end
    rows, columns = {}, room
    for _, part in ipairs(M.parts) do
        if #rows > 0 then rows[#rows + 1] = {} end
        rows[#rows + 1] = { title = part.title }
        for _, entry in ipairs(part) do
            for i, line in ipairs(entry.what and cells.wrap(entry.what, room) or {}) do
                rows[#rows + 1] = { key = i == 1 and entry.typed or "", what = line }
            end
        end
    end
    return rows
end

--- How many of them show at once.
function M.height() return math.max(1, math.min(#M.rows(), look.boxRows() - FIXED)) end
function M.scrolls() return #M.rows() > M.height() end

M.KEYS_WIDTH = KEYS_WIDTH
M.view = cursor.view(function() return #M.rows() end)
-- As lib/keys.lua's, while the help shows.
M.KEYS = {
    { "UpArrow", "K", run = function() M.view.move(-1) end },
    { "DownArrow", "J", run = function() M.view.move(1) end },
    { "PageUp", run = function() M.view.page(-1) end },
    { "PageDown", run = function() M.view.page(1) end },
    { "Home", run = M.view.first },
    { "End", run = M.view.last },
    { "Shift+Slash", "F1", run = M.close },
}

return M
