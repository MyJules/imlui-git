-- A part of a view: its title, then a list, or a message in its place.
local app = require "lib.app"
local cells = require "lib.cells"
local look = require "lib.look"

local s = app.state

local function loading(loader) return loader.slow and "Loading..." or "", "" end

-- What stands in for a value that isn't there yet, or won't be.
local function problem(loader, source)
    if source and source.pending and source.key ~= source.valueKey then return loading(source) end
    if loader.shows() then return nil end
    if loader.error then return "Git didn't answer", loader.error .. "\nF5 asks again." end
    if loader.pending then return loading(loader) end
    return nil
end

---@class PaneOptions
---@field view string
---@field part string  of `view`, as lib/app.lua has them
---@field cursor Cursor
---@field loader Loader  of what the list shows
---@field source? Loader  of what `loader` needs first
---@field model fun(): table[]
---@field delegate fun(item: any, index: integer): any
---@field itemHeight? number
---@field title fun(): string
---@field note fun(): string  what is at the title's end
---@field message? fun(): string?, string?  a title and a text to show instead of the list, nil for the list
---@field header? any  an element for the title's line while `titleShows` says no
---@field titleShows? fun(): boolean

---@param p PaneOptions
return function(p)
    local function hasKeys() return s.view == p.view and s[p.view] == p.part and not s.searching end
    -- What shows instead of the list: a title and a text, nil for the list.
    local function message()
        local title, text = problem(p.loader, p.source)
        if title or not p.message then return title, text end
        return p.message()
    end
    local function hasMessage() return message() ~= nil end

    -- Wrapped here: a Text that wraps can't center its lines.
    local function messageLines()
        local lines, columns = {}, look.width(p.view, p.part) - 4
        local _, text = message()
        for line in (text or ""):gmatch("[^\n]+") do
            local wrapped = cells.wrap(line, columns)
            table.move(wrapped, 1, #wrapped, #lines + 1, lines)
        end
        return lines
    end

    local list = ListView {
        id = p.view .. "_" .. p.part, height = "fill", spacing = 0, itemHeight = p.itemHeight,
        model = p.model, delegate = p.delegate,
        visible = function() return not hasMessage() end,
    }
    p.cursor.list = list

    return Column {
        spacing = 0, height = "fill",
        visible = function() return (look.shows(p.view, p.part)) end,
        width = function() return look.width(p.view, p.part) * look.COLUMN end,
        onPressedChanged = function(_, pressed)
            if pressed and not hasKeys() then app.toPart(p.view, p.part) end
        end,
        p.header or false,
        Row {
            spacing = 2 * look.COLUMN, visible = p.titleShows,
            Text { text = function() return " " .. p.title() end, width = "fill", style = "titleSmall",
                   color = function() return hasKeys() and "primary" or "onSurfaceVariant" end },
            Text { text = p.note, color = "onSurfaceVariant" },
        },
        list,
        Column {
            height = "fill", spacing = 0, justify = "center", align = "center", visible = hasMessage,
            Text { text = function() return (message()) or "" end, style = "titleMedium" },
            Repeater {
                model = messageLines,
                delegate = function(line) return Text { line, color = "onSurfaceVariant" } end,
            },
        },
        Text { text = function() return " " .. (p.loader.error or "") end, color = "error", width = "fill",
               visible = function() return p.loader.error ~= nil and p.loader.shows() end },
    }
end
