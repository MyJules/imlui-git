-- The repository itself: its name and where its HEAD is.
local loader = require "lib.loader"

local M = {}

M.info = loader.new { key = function() return "info" end, ask = function() return git:info() end }

--- HEAD's branch, the one that is being rebased, or HEAD's commit while there is none; "" before it is known.
function M.head()
    local info = M.info.value
    if not info then return "" end
    if info.branch ~= "" then return info.branch end
    return info.rebased ~= "" and info.rebased or info.head:sub(1, 8)
end

--- Whether git waits for a merge's commit.
function M.isMerging() return M.info.value ~= nil and M.info.value.merging end

--- Whether a rebase waits to go on.
function M.isRebasing() return M.info.value ~= nil and M.info.value.rebasing end

--- What to do first while one of the two waits, nil for nothing.
function M.unfinished()
    return M.isMerging() and "Finish the merge first: commit it or abort it."
        or M.isRebasing() and "Finish the rebase first: in Changes c continues it, x aborts it." or nil
end

function M.isEmpty() return M.info.value ~= nil and M.info.value.head == "" end

return M
