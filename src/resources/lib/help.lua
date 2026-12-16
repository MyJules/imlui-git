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
--- How the help shows the keys of `entry`, one of lib/keys.lua's.
function M.typed(entry) return entry.typed or keyLabel(entry[1]) end

--- The help's lines: { title }, { key, what } or, between two parts, {}.
function M.rows()
    local room = look.boxRoom() - KEYS_WIDTH - SCROLL_BAR
    if room == columns then return rows end
    rows, columns = {}, room
    for _, part in ipairs(M.parts) do
        if #rows > 0 then rows[#rows + 1] = {} end
        rows[#rows + 1] = { title = part.title }
        for _, entry in ipairs(part) do
            for i, line in ipairs(entry.description and cells.wrap(entry.description, room) or {}) do
                rows[#rows + 1] = { key = i == 1 and M.typed(entry) or "", what = line }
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

return M
