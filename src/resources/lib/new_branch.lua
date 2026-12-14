-- The branch being named, to be made at the selected branch or commit.
local app = require "lib.app"
local branches = require "lib.branches"
local commits = require "lib.commits"
local work = require "lib.work"

local M = state { name = "", from = "", problem = "", making = false }
local start -- the commit's id

-- The commit to start at and what it is called, nil without one.
local function selected()
    if app.state.view == "branches" then
        local row = branches.cursor.item()
        if row and row.ref then return row.ref.id, row.ref.name end
    elseif app.state.view == "commits" and app.state.ref ~= commits.STASHES then
        local commit = commits.current()
        if commit then return commit.id, commit.shortId .. " " .. commit.subject end
    end
end

function M.canStart() return selected() ~= nil end

function M.open()
    if M.making then
        app.state.box = "branch"
        return
    end
    if work.isTaken() or not M.canStart() then return end
    start, M.from = selected()
    M.name, M.problem = "", ""
    app.state.box = "branch"
    branchName:focus()
end

function M.make()
    if M.making then return end
    local name = M.name:match("^%s*(.-)%s*$")
    if name == "" then
        M.problem = "The name is missing."
        return branchName:focus() -- Enter left it
    end
    M.making, M.problem = true, ""
    local function failed(text)
        M.making, M.problem = false, text
        app.state.box = "branch"
        branchName:focus()
    end
    work.run {
        doing = "Making the branch", movesHead = true, ask = function() return git:createBranch(name, start) end,
        done = function()
            M.making = false
            if app.state.box == "branch" then app.state.box = "" end
            snackbar("On the new branch " .. name)
        end,
        failed = failed, dropped = failed,
    }
end

return M
