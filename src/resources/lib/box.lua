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

local texts = {} -- the one in each box that has one: a cursor.view() of lib/cursor.lua

--- `text` is what PageUp and PageDown scroll in the box `name`.
function M.scrolls(name, text) texts[name] = text end

--- Scrolls the text of the box that is open.
function M.page(by)
    local text = texts[app.state.box]
    if text then text.page(by) end
end

return M
