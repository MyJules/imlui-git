-- What git said when something didn't work, in a box until it is read.
local app = require "lib.app"

local M = state { title = "", text = "" }

function M.show(title, text)
    M.title, M.text = title, text
    app.state.box = "problem"
end

return M
