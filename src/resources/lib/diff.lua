-- A diff that follows the selected file.
local app = require "lib.app"
local cells = require "lib.cells"
local cursor = require "lib.cursor"
local loader = require "lib.loader"

local M = { MOVING = 100 } -- ms: what is passed over quickly isn't asked for

-- About how many columns a line takes, and not less.
local function columns(text)
    local _, tabs = text:gsub("\t", "")
    return #text + tabs * (cells.TAB - 1)
end

--- o.key, o.ask: a loader's. The diff has the loader's fields and `lines()`, `longest` (columns), `highest` (line number)
--- and the `cursor` that moves its view.
function M.new(o)
    local lines = {}
    local d
    d = loader.new {
        key = o.key, ask = o.ask, wait = function() return M.MOVING end,
        done = function(diff, again)
            lines, d.longest, d.highest = diff.lines, 0, 0
            for _, line in ipairs(lines) do
                d.longest = math.max(d.longest, columns(line.text))
                d.highest = math.max(d.highest, line.oldLine or 0, line.newLine or 0)
            end
            if diff.truncated then
                lines[#lines + 1] = { kind = "note", text = ("The diff goes on: these are its first %d lines."):format(#lines) }
            end
            if again then return end
            app.state.column = 0
            d.cursor.first()
        end,
    }
    function d.lines() return lines end
    d.cursor = cursor.view(function() return #lines end)
    return d
end

--- Moves a diff's lines sideways by `columns`.
function M.sideways(d, columns)
    local s = app.state
    s.column = math.max(0, math.min(math.max(0, (d.longest or 0) - 20), s.column + columns))
end

return M
