-- Deleting a branch from the Branches view: one here, or a remote's one on the remote.
local app = require "lib.app"
local branches = require "lib.branches"
local cells = require "lib.cells"
local format = require "lib.format"
local problem = require "lib.problem"
local question = require "lib.question"
local work = require "lib.work"

local M = {}

local SHORT = 8 -- characters of a commit's id

local function say(text) snackbar(text, { duration = 6000 }) end

local function selected()
    local row = branches.cursor.item()
    return app.state.view == "branches" and row and row.ref or nil
end

--- Whether the selected one is a branch that can be deleted.
function M.canStart()
    local ref = selected()
    return ref ~= nil and ref.kind ~= "tag" and not ref.current
end

local function delete(ref, name)
    if work.isTaken() then return end
    local remote = ref.kind == "remote"
    work.run {
        doing = "Deleting " .. name, talks = remote, ask = function() return git:deleteBranch(ref.kind, ref.name, ref.id) end,
        done = function()
            if app.state.ref == ref.name then app.state.ref = "" end -- what Commits would show
            -- With the commit a deleted branch can be made again.
            snackbar(("Deleted %s. It was at %s"):format(name, ref.id:sub(1, SHORT)), { duration = 12000 })
        end,
        failed = function(text) problem.show("Git couldn't delete " .. name, text) end,
    }
end

--- Deletes the selected branch, if that is meant.
function M.start()
    local ref = selected()
    if not ref or work.isTaken() then return end
    if ref.kind == "tag" then return say "Only branches can be deleted here, not tags" end
    if ref.current then return say "You are on this branch: switch to another one first" end
    local name, remote = cells.clean(ref.name), ref.kind == "remote"
    git:onlyIn(ref.kind, ref.name):next(function(lost)
        local now = selected() -- a refresh brings new tables
        if app.state.box ~= "" or not now or now.name ~= ref.name or now.kind ~= ref.kind or now.id ~= ref.id then return end
        local where = remote and "It is deleted on the remote, for everybody who uses it. Your own branches stay."
            or "Only the branch here is deleted, not one on a remote."
        local commits = lost == 0 and "Its commits stay: another branch or a tag has them all."
            or ("%s of it %s in no other branch or tag, and %s lost with it."):format(format.count(lost, "commit"),
                lost == 1 and "is" or "are", lost == 1 and "is" or "are")
        question.ask {
            title = ("Delete %s%s?"):format(name, remote and " on the remote" or ""), text = where .. "\n\n" .. commits,
            answers = { { text = remote and "Delete on the remote" or "Delete", run = function() delete(ref, name) end } },
            first = not remote and lost == 0 and 1 or nil,
        }
    end, function(text) say(tostring(text)) end)
end

return M
