-- Text as it was printed, in a box: in as many rows as it needs, but at most `rows()`. PageUp and PageDown scroll it.
local app = require "lib.app"
local box = require "lib.box"
local cells = require "lib.cells"
local cursor = require "lib.cursor"
local look = require "lib.look"
local session = require "lib.session"

local SETTLING = 4 -- frames in which a list that just showed may move back to where it was

---@class LongTextOptions
---@field box string  the one it is in
---@field state table
---@field key string  state[key]: the text, "" for nothing
---@field columns fun(): integer  the room for it
---@field rows fun(): integer
---@field color? string  a color role

---@param o LongTextOptions
return function(o)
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
        spacing = 0, itemHeight = look.ROW, model = all,
        height = function() return math.max(1, math.min(#all(), o.rows())) * look.ROW end,
        delegate = function(line) return Text { line, color = o.color } end,
    }
    -- A text shows from its start whenever the box opens. A hidden list can't be moved, so that is done once it shows.
    local frames = 0
    local function show() frames = SETTLING end
    session.whileOpen(watch(o.state, o.key, show))
    session.whileOpen(watch(app.state, "box", show))
    session.whileOpen(onFrame(function()
        if frames > 0 and box.isOpen(o.box) and o.state[o.key] ~= "" then
            frames = frames - 1
            view.first()
        end
    end))
    return Column {
        spacing = 0, visible = function() return o.state[o.key] ~= "" end,
        Shortcut { "PageUp", onActivated = function() view.page(-1) end },
        Shortcut { "PageDown", onActivated = function() view.page(1) end },
        view.list,
        Text { "PgUp PgDn show the rest", color = "primary", visible = function() return #all() > o.rows() end },
    }
end
