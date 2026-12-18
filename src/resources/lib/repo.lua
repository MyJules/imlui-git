-- The repository itself: its name and where its HEAD is.
local loader = require "lib.loader"
local work = require "lib.work"

local M = {}

M.info = loader.new {
    key = function() return "info" end,
    ask = function() return git:info() end,
    done = function()
        if work.doing() == "" and not M.info.stale then work.headIsRead() end -- else it was asked before HEAD moved
    end,
}

--- Whether nothing that is about HEAD may start now, which is said then. While it moves, a question would name the
--- branch one was on, and the answer would be done to the next one.
function M.isTaken()
    if work.isTaken() then return true end
    local mover = work.headMover()
    if mover then snackbar(mover .. ": wait for it") end
    return mover ~= nil
end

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

--- What else git is in the middle of, begun in a terminal and finished there: "am", "cherry-pick", "revert" or
--- "bisect"; nil for nothing.
function M.underWay()
    local info = M.info.value
    return info ~= nil and info.underWay ~= "" and info.underWay or nil
end

--- What to do first while something waits that another change would get in the way of, nil for nothing. A bisect
--- waits for nothing.
function M.unfinished()
    if M.isMerging() then return "Finish the merge first: commit it or abort it." end
    if M.isRebasing() then return "Finish the rebase first: in Changes c continues it, x aborts it." end
    local other = M.underWay()
    if other == "am" then
        return "`git am` is applying patches. Finish it first: `git am --continue` or `git am --abort` in a terminal."
    elseif other == "cherry-pick" or other == "revert" then
        return ("Finish the %s first: `git %s --continue` or `git %s --abort` in a terminal."):format(other, other,
            other)
    end
    return nil
end

function M.isEmpty() return M.info.value ~= nil and M.info.value.head == "" end

return M
