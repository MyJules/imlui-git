-- Branches, remote branches and tags.
local app = require "lib.app"
local commits = require "lib.commits"
local cursor = require "lib.cursor"
local grouped = require "lib.grouped"
local loader = require "lib.loader"

local M = {}

local function kind(name) return function(ref) return ref.kind == name end end
local GROUPS = {
    { title = "Branches", has = kind "branch" },
    { title = "Remote branches", has = kind "remote" },
    { title = "Tags", has = kind "tag" },
}

local rows = {}
M.refs = loader.new {
    key = function() return app.state.view == "branches" and "refs" or nil end,
    ask = function() return git:refs() end,
    done = function(refs)
        local was = (M.cursor.item() or {}).ref
        rows = grouped(refs, GROUPS, function(ref) return { ref = ref } end)
        M.cursor.find(function(row)
            local ref = row.ref
            if not ref then return false end
            if was then return ref.name == was.name and ref.kind == was.kind end
            return ref.current
        end, M.cursor.index)
    end,
}
function M.rows() return rows end
M.cursor = cursor.row(M.rows)

--- Shows the selected branch's commits.
function M.open()
    local row = M.cursor.item()
    if row and row.ref then commits.showRef(row.ref.current and "" or row.ref.name) end
end

return M
