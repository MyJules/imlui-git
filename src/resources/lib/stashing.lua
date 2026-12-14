-- Stashes: putting aside what isn't committed, and what to do with them in their list, which takes the commits' place.
local app = require "lib.app"
local cells = require "lib.cells"
local changes = require "lib.changes"
local commits = require "lib.commits"
local format = require "lib.format"
local problem = require "lib.problem"
local question = require "lib.question"
local repo = require "lib.repo"
local work = require "lib.work"

local M = state { message = "", untracked = false, problem = "", making = false }

local function say(text) snackbar(text, { duration = 6000 }) end

-- How many files are changed, and how many are only untracked. One that is in two groups is one file.
local function counts()
    local seen, changed = {}, 0
    for _, row in ipairs(changes.rows()) do
        if row.path and row.change ~= "untracked" and not seen[row.path] then
            seen[row.path], changed = true, changed + 1
        end
    end
    return changed, changes.count("Untracked")
end

--- Why nothing can be stashed, nil if something can.
function M.obstacle()
    if #changes.rows() == 0 then return "Nothing to stash: the work tree is clean." end
    if repo.isEmpty() then return "Nothing can be stashed before the first commit." end
    if repo.isMerging() then return "Finish the merge first: commit it or abort it." end
    return changes.count("Conflicts") > 0 and "A conflict is left: resolve it in an editor, then mark it with Space." or nil
end

function M.hasUntracked() return changes.count("Untracked") > 0 end

--- What will be put aside: "3 changed files. 1 untracked file stays."
function M.what()
    local changed, untracked = counts()
    local files, new = format.count(changed, "changed file"), format.count(untracked, "untracked file")
    if untracked == 0 then return files .. "." end
    if not M.untracked then return ("%s. %s %s."):format(files, new, untracked == 1 and "stays" or "stay") end
    return changed == 0 and new .. "." or ("%s and %s."):format(files, new)
end

--- Opens the box, or says why there is nothing to stash.
function M.open()
    if M.making then
        app.state.box = "stash"
        return
    end
    if work.isTaken() then return end
    local obstacle = M.obstacle()
    if obstacle then return say(obstacle) end
    M.problem = ""
    if counts() == 0 then M.untracked = true end
    app.state.box = "stash"
    stashMessage:focus()
end

function M.make()
    if M.making or work.isTaken() then return end
    if not M.untracked and counts() == 0 then
        M.problem = "Only untracked files are there: tick them."
        return
    end
    M.making, M.problem = true, ""
    local message = M.message:match("^%s*(.-)%s*$")
    local function failed(text)
        M.making, M.problem = false, text
        app.state.box = "stash"
        stashMessage:focus()
    end
    work.run {
        doing = "Stashing", ask = function() return git:stash(message, M.untracked) end,
        done = function()
            M.making, M.message = false, ""
            if app.state.box == "stash" then app.state.box = "" end
            app.state.changes = "files" -- the diff that had the keys is gone
            snackbar("Stashed" .. (message ~= "" and ": " .. message or "") .. ". Z lists the stashes")
        end,
        failed = failed, dropped = failed,
    }
end

--- Whether the stashes are what the Commits view shows.
function M.isListed() return app.state.view == "commits" and app.state.ref == commits.STASHES end
function M.list() if not M.isListed() then commits.showRef(commits.STASHES) end end

--- The selected stash, nil for none.
function M.current() return M.isListed() and commits.current() or nil end

local function bring(keep)
    local stash = M.current()
    if not stash or work.isTaken() then return end
    work.run {
        doing = "Bringing back the stash", ask = function() return git:unstash(stash.id, keep) end,
        done = function(result)
            if M.isListed() then
                commits.showRef("")
                changes.show()
                app.state.changes = "files"
            end
            if #result.conflicts == 0 then
                return snackbar((keep and "Brought back, and kept: " or "Brought back: ") .. cells.clean(stash.subject))
            end
            problem.show("The stash came back with conflicts",
                ("Resolve %s in an editor, then mark %s with Space. The stash is kept: delete it when you are done.\n\n  %s")
                    :format(#result.conflicts == 1 and "the file" or "these files", #result.conflicts == 1 and "it" or "each",
                        table.concat(result.conflicts, "\n  ")))
        end,
        failed = function(text) problem.show("Git couldn't bring the stash back", text) end,
    }
end

--- Puts the selected stash back into the files; it goes from the list.
function M.pop() bring(false) end
--- The same, and it stays.
function M.apply() bring(true) end

--- Deletes the selected stash, if that is meant.
function M.drop()
    local stash = M.current()
    if not stash or work.isTaken() then return end
    question.ask {
        title = "Delete the stash?",
        text = cells.clean(stash.subject) .. "\n\nWhat is in it isn't in the files or in a commit. This can't be undone.",
        answers = { { text = "Delete", run = function()
            if work.isTaken() then return end
            work.run {
                doing = "Deleting the stash", ask = function() return git:dropStash(stash.id) end,
                done = function() snackbar("Deleted: " .. cells.clean(stash.subject)) end,
                failed = function(text) problem.show("Git couldn't delete the stash", text) end,
            }
        end } },
    }
end

return M
