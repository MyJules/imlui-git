-- What the app shows: the view, the part of it that has the keys, the branch, the search. What git knows is asked for it
-- (lib/loader.lua).
local M = {}

-- Each view's parts, each one the details of the one before: Enter goes on to the next, Escape back.
M.PARTS = {
    commits = { "list", "commit", "diff" },
    changes = { "files", "diff" },
    branches = { "list" },
}

local s = state {
    view = "commits",
    commits = "list", changes = "files", branches = "list", -- the part of each view that has the keys
    ref = "",                       -- whose commits show; "": HEAD's; commits.STASHES
    search = "", searching = false, -- searching: while it is typed
    column = 0,                     -- of a diff's lines, the first one that shows
    box = "",                       -- the box over it all, "" for none: "commit", "branch", "stash", "question", "problem", "help"
}
M.state = s

--- The place in its view of the part that has the keys.
function M.depth(view)
    for i, part in ipairs(M.PARTS[view]) do
        if part == s[view] then return i end
    end
end

function M.show(view)
    s.searching = false
    s.view = view
end

--- Gives part `part` of view `view` the keys.
function M.toPart(view, part)
    M.show(view)
    s[view] = part
end

--- To the part `by` after the one with the keys. Returns whether there is one.
function M.step(by)
    local part = M.PARTS[s.view][M.depth(s.view) + by]
    if part then M.toPart(s.view, part) end
    return part ~= nil
end

return M
