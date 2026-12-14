-- What git said when something didn't work.
local app = require "lib.app"
local long_text = require "views.long_text"
local look = require "lib.look"
local problem = require "lib.problem"

local function close() if app.state.box == "problem" then app.state.box = "" end end

return Dialog {
    title = function() return problem.title end,
    width = function() return look.boxColumns() * 8 end,
    open = function() return app.state.box == "problem" end,
    onClosed = close,
    long_text.new { box = "problem", state = problem, key = "text",
                    columns = look.boxRoom, rows = function() return look.boxRows() - 7 end },
    actions = { Button { "Close", onClicked = close } },
}
