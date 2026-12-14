-- A line of a list: a mark and a background on the current one. A press goes to it, another one opens it.
local app = require "lib.app"
local actions = require "lib.actions"
local look = require "lib.look"

local s = app.state

--- `pane`: { view, part, cursor }. `content`: what goes in the line, a Row's children.
return function(pane, index, content)
    local function current() return pane.cursor.index == index end
    local function hasKeys() return s[pane.view] == pane.part and not s.searching end
    content.spacing, content.width = look.COLUMN, "fill"
    return Box {
        height = look.ROW,
        onPressedChanged = function(_, pressed)
            if not pressed then return end
            local again = current() and hasKeys()
            app.toPart(pane.view, pane.part)
            if again then actions.open() else pane.cursor.to(index) end
        end,
        Rectangle { width = "fill", height = look.ROW, visible = current,
                    color = function() return hasKeys() and "primaryContainer" or "surfaceContainerHigh" end },
        Row {
            spacing = 0,
            Text { text = function() return current() and "\u{258C}" or "" end, width = look.COLUMN, color = "primary" },
            Row(content),
        },
    }
end
