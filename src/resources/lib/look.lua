-- How the screen is shared, in columns and rows of characters, and the colors the theme has no role for.
local app = require "lib.app"

local M = { COLUMN = 8, ROW = 16 } -- dp: the size of a character, for the places where the UI wants dp

local FILE = "look.lua"
local theme = themeState { dark = ui.storage.read(FILE) ~= "light" }

function M.switchTheme()
    theme.dark = not theme.dark
    ui.storage.write(FILE, theme.dark and "dark" or "light")
end

local function pair(dark, light) return function() return isDark() and dark or light end end
M.added = pair("#9ECE6A", "#33691E")
M.deleted = pair("#F7768E", "#B32046")
M.tag = pair("#E0AF68", "#8A5300")
M.remote = pair("#7DCFFF", "#00677D")

function M.columns() return windowSize() // M.COLUMN end

function M.rows() return select(2, windowSize()) // M.ROW end

--- Whether there is room for empty lines between the parts.
function M.roomy() return M.rows() >= 20 end

--- The width of a box over the screen, and what its border leaves of it.
function M.boxColumns() return math.min(82, M.columns() - 2) end
function M.boxRoom() return M.boxColumns() - 8 end
--- The most rows it may have.
function M.boxRows() return M.rows() * 9 // 10 end

local WIDE = 110
local GAP = 3 -- between two parts, with the line in it
-- The left one's share of a wide screen.
local SHARE = { list = 0.56, commit = 0.42, files = 0.42 }

--- The places of the first and the last part of `view` that show: the one with the keys and, on a wide screen, its
--- details.
local function shown(view)
    local depth, parts = app.depth(view), #app.PARTS[view]
    if parts == 1 or M.columns() < WIDE then return depth, depth end
    local first = math.min(depth, parts - 1)
    return first, first + 1
end

--- Whether a part shows, and whether it has its details beside it.
function M.shows(view, part)
    if app.state.view ~= view then return false, false end
    local first, last = shown(view)
    local parts = app.PARTS[view]
    return parts[first] == part or parts[last] == part, parts[first] == part and last > first
end

--- A part's width in characters.
function M.width(view, part)
    local first, last = shown(view)
    if first == last then return M.columns() end
    local parts = app.PARTS[view]
    local left = math.floor(M.columns() * SHARE[parts[first]])
    return part == parts[first] and left or M.columns() - left - GAP
end

return M
