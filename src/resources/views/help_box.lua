-- The help: lib/help.lua's lines, in as many rows as fit.
local help = require "lib.help"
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

return dialog("help", {
    title = "Keys",
    list,
    actions = { Button { "Close", onClicked = help.close } },
})
