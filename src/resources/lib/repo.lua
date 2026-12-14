-- The repository itself: its name and where its HEAD is.
local loader = require "lib.loader"

local M = {}

M.info = loader.new { key = function() return "info" end, ask = function() return git:info() end }

--- HEAD's branch, or its commit while there is none; "" before it is known.
function M.head()
    local info = M.info.value
    if not info then return "" end
    return info.branch ~= "" and info.branch or info.head:sub(1, 8)
end

--- Whether git waits for a merge's commit.
function M.isMerging() return M.info.value ~= nil and M.info.value.merging end

function M.isEmpty() return M.info.value ~= nil and M.info.value.head == "" end

return M
