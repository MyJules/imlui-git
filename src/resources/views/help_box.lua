-- The help: lib/help.lua's lines, in as many rows as fit, and the keys that move them.
local help = require "lib.help"
local line = require "lib.line"
local look = require "lib.look"
local dialog = require "views.dialog"

local list = ListView {
    spacing = 0, itemHeight = look.ROW, model = help.rows,
    height = function() return help.height() * look.ROW end,
    delegate = function(row)
        if row.title then return Text { row.title, style = "titleSmall" } end
        return Row {
            spacing = 0,
            Text { row.key or "", width = help.KEYS_WIDTH * look.COLUMN, color = "primary" },
            Text { row.what or "" },
        }
    end,
}
help.view.list = list

local function scrolls() return help.scrolls() and "scroll" end
local function move(by) return function() help.view.move(by) end end
local function page(by) return function() help.view.page(by) end end

return dialog("help", {
    title = "Keys \u{00B7} imlui git " .. git.version,
    Shortcut { keys = { "UpArrow", "K" }, onActivated = move(-1), hint = scrolls, priority = line.priority "move" },
    Shortcut { keys = { "DownArrow", "J" }, onActivated = move(1), hint = scrolls, priority = line.priority "move" },
    Shortcut { "PageUp", onActivated = page(-1) },
    Shortcut { "PageDown", onActivated = page(1) },
    Shortcut { "Home", onActivated = function() help.view.first() end },
    Shortcut { "End", onActivated = function() help.view.last() end },
    Shortcut { keys = { "Shift+Slash", "F1" }, onActivated = function() help.close() end },
    list,
    actions = { Button { "Close", onClicked = help.close } },
})
