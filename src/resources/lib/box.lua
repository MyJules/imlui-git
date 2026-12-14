-- The box over the screen: there is one at a time, and it has the keys for itself.
local app = require "lib.app"

local M = {}

--- Opens the box `name`, in the place of the one that is open.
function M.open(name) app.state.box = name end

function M.isOpen(name) return app.state.box == name end
function M.isAnyOpen() return app.state.box ~= "" end

--- Closes the box `name`. Another one that has taken its place stays.
function M.close(name)
    if M.isOpen(name) then app.state.box = "" end
end

return M
