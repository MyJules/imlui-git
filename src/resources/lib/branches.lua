-- Branches, remote branches and tags.
local app = require "lib.app"
local commits = require "lib.commits"
local cursor = require "lib.cursor"
local grouped = require "lib.grouped"
local loader = require "lib.loader"
local place = require "lib.place"
local repo = require "lib.repo"
local tell = require "lib.tell"
local work = require "lib.work"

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
        place.keep(M.cursor, function(row)
            local ref = row.ref
            if not ref then return false end
            if was then return ref.name == was.name and ref.kind == was.kind end
            return ref.current
        end, M.cursor.index)
    end,
}
function M.rows() return rows end
M.cursor = cursor.row(M.rows)

--- Whether the selected one can be switched to.
function M.canSwitch()
    local row = M.cursor.item()
    return row ~= nil and row.ref ~= nil and row.ref.kind ~= "tag" and not row.ref.current
end

--- Switches to the selected branch; for a remote's one to the local one, which is made if there is none.
function M.switch()
    if not M.canSwitch() or repo.isTaken() then return end
    local ref = M.cursor.item().ref
    work.run {
        doing = "Switching", movesHead = true, ask = function() return git:switchTo(ref.kind, ref.name) end,
        done = function(name)
            commits.startAfresh()
            snackbar("On " .. name)
        end,
        failed = tell.failure("Git couldn't switch to " .. ref.name),
    }
end

--- Shows the selected branch's commits.
function M.open()
    local row = M.cursor.item()
    if row and row.ref then commits.showRef(row.ref.current and "" or row.ref.name) end
end

return M
