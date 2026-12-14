-- What git said when something didn't work.
local box = require "lib.box"
local dialog = require "views.dialog"
local long_text = require "views.long_text"
local look = require "lib.look"
local problem = require "lib.problem"

local function close() box.close "problem" end

return dialog("problem", {
    title = function() return problem.title end,
    long_text.new { box = "problem", state = problem, key = "text",
                    columns = look.boxRoom, rows = function() return look.boxRows() - 7 end },
    actions = { Button { "Close", onClicked = close } },
})
