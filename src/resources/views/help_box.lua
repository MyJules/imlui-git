-- The help: lib/help.lua's lines, in as many rows as fit.
local app = require "lib.app"
local help = require "lib.help"
local look = require "lib.look"

local list = ListView {
    spacing = 0, itemHeight = 16, model = help.rows,
    height = function() return help.height() * 16 end,
    delegate = function(row)
        if row.title then return Text { row.title, style = "titleSmall" } end
        return Row {
            spacing = 0,
            Text { row.key or "", width = help.KEYS_WIDTH * 8, color = "primary" },
            Text { row.what or "" },
        }
    end,
}
help.view.list = list

return Dialog {
    title = "Keys",
    width = function() return look.boxColumns() * 8 end,
    open = function() return app.state.box == "help" end,
    onClosed = help.close,
    list,
    actions = { Button { "Close", onClicked = help.close } },
}
