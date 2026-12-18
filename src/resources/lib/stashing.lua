-- Stashes: putting aside what isn't committed, and what to do with them in their list, which takes the commits' place.
local app = require "lib.app"
local box = require "lib.box"
local cells = require "lib.cells"
local changes = require "lib.changes"
local commits = require "lib.commits"
local format = require "lib.format"
local problem = require "lib.problem"
local question = require "lib.question"
local repo = require "lib.repo"
local tell = require "lib.tell"
local work = require "lib.work"

-- part: "everything", "staged" or "file", as in git:stash(); parts: those there are to choose from; file: the one that
-- was selected when the box was opened, whatever the cursor is on by now.
local M = state { message = "", untracked = false, problem = "", making = false, part = "everything", parts = {},
                  file = { path = "", untracked = false } }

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
    return repo.unfinished() or changes.conflict()
end

function M.hasUntracked() return changes.count("Untracked") > 0 end

-- What can be put aside without the rest. With nothing to choose there are no parts.
local function findParts()
    local selected, isStaged, isOther, others = changes.cursor.item(), false, false, false
    for _, row in ipairs(changes.rows()) do
        if row.path then
            if row.staged then isStaged = true else isOther = true end
            others = others or selected ~= nil and row.path ~= selected.path
        end
    end
    local parts = { "everything" }
    if isStaged and isOther then parts[#parts + 1] = "staged" end
    if selected and selected.path and others then
        parts[#parts + 1] = "file"
        M.file = { path = selected.path, untracked = selected.change == "untracked" }
    end
    M.parts = #parts > 1 and parts or {}
end

--- Takes `part`. The keys go on to what is left to do, so that Enter stashes.
function M.choose(part)
    M.part, M.problem = part, ""
    local field = M.message == "" and stashMessage or stashButton
    field:focus()
end

--- A part as it is called in the box, in at most `columns`.
function M.nameOf(part, columns)
    if part == "everything" then return "Everything" end
    if part == "staged" then return "Only what is staged" end
    return "Only " .. cells.lastPart(cells.clean(M.file.path), columns - #"Only ")
end

--- Whether the untracked files are a question: the parts have their own answer to it.
function M.asksForUntracked() return M.part == "everything" and M.hasUntracked() end

--- What will be put aside: "3 changed files. 1 untracked file stays."
function M.what()
    if M.part == "staged" then
        return format.count(changes.count("Staged"), "staged file") .. ". What isn't staged stays."
    elseif M.part == "file" then
        if M.file.path:sub(-1) == "/" then return "The untracked files in this folder. All else stays." end
        return M.file.untracked and "1 untracked file. All else stays." or "1 file, all its changes. All else stays."
    end
    local changed, untracked = counts()
    local files, new = format.count(changed, "changed file"), format.count(untracked, "untracked file")
    if untracked == 0 then return files .. "." end
    if not M.untracked then return ("%s. %s %s."):format(files, new, untracked == 1 and "stays" or "stay") end
    return changed == 0 and new .. "." or ("%s and %s."):format(files, new)
end

--- Opens the box, or says why there is nothing to stash.
function M.open()
    if M.making then
        box.open "stash"
        return
    end
    if work.isTaken() then return end
    local obstacle = M.obstacle()
    if obstacle then return tell.why(obstacle) end
    M.problem, M.part = "", "everything"
    findParts()
    M.untracked = counts() == 0 -- with nothing else there, they are what is meant
    box.open "stash"
    stashMessage:focus()
end

function M.make()
    if M.making or work.isTaken() then return end
    if M.part == "everything" and not M.untracked and counts() == 0 then
        M.problem = "Only untracked files are there: tick them."
        return
    end
    M.making, M.problem = true, ""
    local message = M.message:match("^%s*(.-)%s*$")
    local function failed(text)
        M.making, M.problem = false, text
        box.open "stash"
        stashMessage:focus()
    end
    work.run {
        doing = "Stashing",
        ask = function()
            return git:stash { part = M.part, path = M.part == "file" and M.file.path or "", message = message,
                               untracked = M.part == "everything" and M.untracked }
        end,
        done = function()
            M.making, M.message = false, ""
            box.close "stash"
            app.state.changes = "files" -- the diff that had the keys is gone
            snackbar("Stashed" .. (message ~= "" and ": " .. message or "") .. ". Z lists the stashes")
        end,
        failed = failed, dropped = failed,
    }
end

--- Whether the stashes are what the Commits view shows.
function M.isListed() return app.state.view == "commits" and commits.hasStashes() end
function M.list() if not M.isListed() then commits.showStashes() end end

--- The selected stash, nil for none.
function M.current() return M.isListed() and commits.current() or nil end

local function bring(keep)
    local stash = M.current()
    if not stash then return end
    work.start {
        doing = "Bringing back the stash", once = "stash " .. stash.id,
        ask = function() return git:unstash(stash.id, keep) end,
        done = function(result)
            if M.isListed() then
                commits.showRef("")
                changes.show()
                app.state.changes = "files"
            end
            if result.resolved or #result.conflicts > 0 then work.stay() end -- not quit over what is said now
            if result.resolved then
                return problem.show("The stash came back as you resolved it before",
                    "It had conflicts, and git resolved them as you did the last time. Look at the files. The stash "
                        .. "is kept: delete it when you are done.")
            end
            if #result.conflicts == 0 then
                return snackbar((keep and "Brought back, and kept: " or "Brought back: ") .. cells.clean(stash.subject))
            end
            local files, each = "these files", "each"
            if #result.conflicts == 1 then files, each = "the file", "it" end
            problem.show("The stash came back with conflicts",
                ("Resolve %s in an editor, then mark %s with Space. The stash is kept: delete it when you are done."
                    .. "\n\n  %s"):format(files, each, table.concat(result.conflicts, "\n  ")))
        end,
        failed = tell.failure("Git couldn't bring the stash back"),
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
    question.confirm {
        title = "Delete the stash?",
        text = cells.clean(stash.subject)
            .. "\n\nWhat is in it isn't in the files or in a commit. This can't be undone.",
        answer = "Delete",
        job = {
            doing = "Deleting the stash", ask = function() return git:dropStash(stash.id) end,
            done = function() snackbar("Deleted: " .. cells.clean(stash.subject)) end,
            failed = tell.failure "Git couldn't delete the stash",
        },
    }
end

return M
