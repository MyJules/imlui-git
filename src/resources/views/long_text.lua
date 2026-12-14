-- Text as it was printed, in a box: in as many rows as it needs, but at most `rows()`. PageUp and PageDown scroll it.
local app = require "lib.app"
local box = require "lib.box"
local cells = require "lib.cells"
local cursor = require "lib.cursor"

local M = {}
local views = {} -- by box

--- Scrolls the text of the box that is open.
function M.page(by)
    local view = views[app.state.box]
    if view then view.page(by) end
end

--- o.box: the box it is in; o.state, o.key: where the text is, "" for nothing; o.columns(), o.rows(): the room for it;
--- o.color: a color role.
function M.new(o)
    local text, columns, lines
    local function all()
        local now, room = o.state[o.key], o.columns()
        if now ~= text or room ~= columns then
            text, columns, lines = now, room, {}
            for line in (text:gsub("%s+$", "") .. "\n"):gmatch("(.-)\n") do
                local wrapped = cells.wrap(cells.clean(line), columns)
                table.move(wrapped, 1, #wrapped, #lines + 1, lines)
            end
        end
        return lines
    end
    local view = cursor.view(function() return #all() end)
    view.list = ListView {
        spacing = 0, itemHeight = 16, model = all,
        height = function() return math.max(1, math.min(#all(), o.rows())) * 16 end,
        delegate = function(line) return Text { line, color = o.color } end,
    }
    views[o.box] = view
    -- A text shows from its start whenever the box opens. The list keeps where it was while it was hidden, so it is told once it shows.
    local frames = 0
    local function show() frames = 4 end
    watch(o.state, o.key, show)
    watch(app.state, "box", show)
    onFrame(function()
        if frames > 0 and box.isOpen(o.box) and o.state[o.key] ~= "" then
            frames = frames - 1
            view.first()
        end
    end)
    return Column {
        spacing = 0, visible = function() return o.state[o.key] ~= "" end,
        view.list,
        Text { "PgUp PgDn show the rest", color = "primary", visible = function() return #all() > o.rows() end },
    }
end

return M
