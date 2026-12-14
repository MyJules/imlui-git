-- The help: every key and what it does, in a box. lib/keys.lua fills it.
local app = require "lib.app"
local cells = require "lib.cells"
local cursor = require "lib.cursor"
local look = require "lib.look"

local KEYS_WIDTH = 16 -- columns
local SCROLL_BAR = 1 -- a line as wide as the list would be cut, and cost it a row for a bar of its own

local M = { parts = {} } -- { title, { key, what }... }s

function M.show()
    app.state.searching = false
    app.state.box = "help"
end
function M.close() if app.state.box == "help" then app.state.box = "" end end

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
            for i, line in ipairs(cells.wrap(entry.what, room)) do
                rows[#rows + 1] = { key = i == 1 and entry.key or "", what = line }
            end
        end
    end
    return rows
end

--- How many of them show at once.
function M.height() return math.max(1, math.min(#M.rows(), look.boxRows() - 7)) end
function M.scrolls() return #M.rows() > M.height() end

M.KEYS_WIDTH = KEYS_WIDTH
M.view = cursor.view(function() return #M.rows() end)
-- As lib/keys.lua's, while the help shows.
M.KEYS = {
    { { "UpArrow", "K" }, function() M.view.move(-1) end },
    { { "DownArrow", "J" }, function() M.view.move(1) end },
    { { "PageUp" }, function() M.view.page(-1) end },
    { { "PageDown" }, function() M.view.page(1) end },
    { { "Home" }, M.view.first },
    { { "End" }, M.view.last },
    { { "Shift+Slash", "F1" }, M.close },
}

return M
