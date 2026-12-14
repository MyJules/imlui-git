-- What git said when something didn't work, in a box until it is read.
local box = require "lib.box"

local M = state { title = "", text = "" }

function M.show(title, text)
    M.title, M.text = title, text
    box.open "problem"
end

return M
