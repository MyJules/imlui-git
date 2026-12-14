-- What git said when something didn't work.
local box = require "lib.box"
local look = require "lib.look"
local problem = require "lib.problem"
local dialog = require "views.dialog"
local long_text = require "views.long_text"

local FIXED = 7 -- rows of the box beside the text

local function close() box.close "problem" end

return dialog("problem", {
    title = function() return problem.title end,
    long_text { box = "problem", state = problem, key = "text",
                columns = look.boxRoom, rows = function() return look.boxRows() - FIXED end },
    actions = { Button { "Close", onClicked = close } },
})
