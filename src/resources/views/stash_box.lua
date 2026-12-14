-- The box changes are put aside in.
local app = require "lib.app"
local long_text = require "views.long_text"
local look = require "lib.look"
local stashing = require "lib.stashing"

local function close() if app.state.box == "stash" then app.state.box = "" end end
local function isFree() return not stashing.making end

return Dialog {
    title = "Stash", spacing = 0,
    width = function() return look.boxColumns() * 8 end,
    open = function() return app.state.box == "stash" end,
    onClosed = close,
    Text { text = stashing.what, width = "fill", wrap = true, color = "onSurfaceVariant" },
    Text { "Message, if it needs one", color = "onSurfaceVariant" },
    TextField { id = "stashMessage", width = "fill", text = bind(stashing, "message"), onAccepted = stashing.make,
                onCanceled = close, readOnly = function() return stashing.making end },
    Checkbox { "Untracked files too", id = "stashUntracked", checked = bind(stashing, "untracked"), enabled = isFree,
               visible = stashing.hasUntracked },
    long_text.new { box = "stash", state = stashing, key = "problem", color = "error", columns = look.boxRoom,
                    rows = function() return look.boxRows() - 12 end },
    actions = {
        Button { "Cancel", variant = "text", onClicked = close },
        Button { "Stash", enabled = isFree, onClicked = stashing.make },
    },
}
