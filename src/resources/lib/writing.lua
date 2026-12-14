-- The commit being written: its message, which stays until the commit is made, and what came of it.
local app = require "lib.app"
local changes = require "lib.changes"
local format = require "lib.format"
local repo = require "lib.repo"
local staging = require "lib.staging"
local work = require "lib.work"

local M = state { summary = "", description = "", committing = false, problem = "" }

local function trim(text) return text:match("^%s*(.-)%s*$") end

-- The message git had ready, as it was filled in: as good as none, so a newer one replaces it.
local prepared = { summary = "", description = "" }
local function isUntouched() return M.summary == prepared.summary and M.description == prepared.description end

local function fill(text)
    local summary, rest = trim(text):match("^([^\n]*)\n*(.*)$")
    prepared = { summary = summary, description = rest }
    M.summary, M.description = summary, rest
end

--- Why nothing can be committed, nil if something can.
function M.obstacle()
    if changes.count("Conflicts") > 0 then
        return "A conflict is left: resolve it in an editor, then mark it with Space."
    end
    if changes.count("Staged") > 0 or repo.isMerging() then return nil end
    if #changes.rows() == 0 then return "Nothing to commit: the work tree is clean." end
    return "Nothing is staged: Space stages a file, a all of them."
end

--- What will be committed: "3 files on main".
function M.what()
    local info = repo.info.value
    if not info then return "" end
    local files = format.count(changes.count("Staged"), "file")
    if repo.isMerging() then files = "The merge, " .. files end
    if info.branch == "" then return ("%s on no branch: HEAD is detached at %s"):format(files, repo.head()) end
    return ("%s on %s%s"):format(files, info.branch, info.head == "" and ", its first commit" or "")
end

--- Opens the box, or says why there is nothing to commit.
function M.open()
    if M.committing then
        app.state.box = "commit"
        return
    end
    if work.isTaken() then return end
    local obstacle = not staging.isBusy() and M.obstacle()
    if obstacle then return snackbar(obstacle, { duration = 6000 }) end
    if isUntouched() then
        fill ""
        git:preparedMessage():next(function(text)
            if isUntouched() and not M.committing then fill(text) end
        end, function() end) -- the message is the user's anyway
    end
    M.problem = ""
    changes.status.stale, repo.info.stale = true, true
    app.state.box = "commit"
    commitSummary:focus()
end

function M.commit()
    if M.committing or work.isTaken() then return end
    M.problem = trim(M.summary) == "" and "The summary is missing." or M.obstacle() or ""
    if M.problem ~= "" then return commitSummary:focus() end -- Enter left it
    M.committing = true
    local summary, description = trim(M.summary), M.description:gsub("%s+$", "")
    work.run {
        doing = "Committing",
        ask = function() return git:makeCommit(summary .. (description ~= "" and "\n\n" .. description or "") .. "\n") end,
        done = function(id)
            M.committing = false
            fill ""
            if app.state.box == "commit" then app.state.box = "" end
            snackbar(("Committed %s: %s"):format(id, summary))
        end,
        failed = function(text)
            M.committing, M.problem = false, text
            app.state.box = "commit"
            commitButton:focus() -- Enter tries again
        end,
    }
end

return M
