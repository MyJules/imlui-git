-- The box a new branch is named in.
local app = require "lib.app"
local long_text = require "views.long_text"
local look = require "lib.look"
local new_branch = require "lib.new_branch"

local function close() if app.state.box == "branch" then app.state.box = "" end end

return Dialog {
    title = "New branch", spacing = 0,
    width = function() return look.boxColumns() * 8 end,
    open = function() return app.state.box == "branch" end,
    onClosed = close,
    Text { text = function() return "At " .. new_branch.from end, width = "fill", color = "onSurfaceVariant" },
    Text { "Name", color = "onSurfaceVariant" },
    TextField { id = "branchName", width = "fill", text = bind(new_branch, "name"), onAccepted = new_branch.make,
                onCanceled = close, readOnly = function() return new_branch.making end },
    long_text.new { box = "branch", state = new_branch, key = "problem", color = "error", columns = look.boxRoom,
                    rows = function() return look.boxRows() - 10 end },
    actions = {
        Button { "Cancel", variant = "text", onClicked = close },
        Button { "Create", enabled = function() return not new_branch.making end, onClicked = new_branch.make },
    },
}
