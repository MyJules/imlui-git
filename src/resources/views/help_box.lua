-- The help: lib/help.lua's lines, in as many rows as fit.
local dialog = require "views.dialog"
local help = require "lib.help"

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

return dialog("help", {
    title = "Keys",
    list,
    actions = { Button { "Close", onClicked = help.close } },
})
