-- The commit being written, a new one or the last one amended: its message, which stays until the commit is made, and
-- what came of it.
local app = require "lib.app"
local box = require "lib.box"
local changes = require "lib.changes"
local format = require "lib.format"
local repo = require "lib.repo"
local session = require "lib.session"
local staging = require "lib.staging"
local tell = require "lib.tell"
local work = require "lib.work"

local M = state { summary = "", description = "", amending = false, committing = false, problem = "",
                  reading = false } -- the last commit is read, to be amended

local function trim(text) return text:match("^%s*(.-)%s*$") end

-- The message git had ready, as it was filled in: as good as none, so a newer one replaces it.
local prepared = { summary = "", description = "" }
local function isUntouched() return M.summary == prepared.summary and M.description == prepared.description end

-- The summary is the whole first paragraph, as git's subject is: its lines joined by spaces.
local function prepare(text)
    local first, rest = trim(text):match("^(.-)\n%s-\n(.*)$")
    if not first then first, rest = trim(text), "" end
    prepared = { summary = trim((first:gsub("%s*\n%s*", " "))), description = (rest:gsub("^%s*\n", "")) }
end
local function fill(text)
    prepare(text)
    M.summary, M.description = prepared.summary, prepared.description
end

-- The text of the other one, a new commit's while the last one is amended: neither is lost for the other.
local other = { summary = "", description = "", prepared = prepared }
local last -- the commit the amend is for, as git:lastCommit() has it
local writtenFor -- the short id of the one the amend's text was written for, if that is another one
local function turnTo(amending)
    if M.amending == amending then return end
    local now = { summary = M.summary, description = M.description, prepared = prepared }
    M.amending, M.summary, M.description, prepared = amending, other.summary, other.description, other.prepared
    other = now
end

-- What was written for a new commit and not committed, by the repository's folder: it is there again the next time
-- the app runs, also after it was quit with the box open. `{ summary, description, time, pending }`: `pending` is the
-- text written while a merge or something else begun in a terminal waits for its commit, `{ summary, description,
-- head, what, prepared }` as openedFor below, apart from the other one, which is for the commit after it.
local drafts = savedState("drafts.lua", {})
-- Those of repositories that are gone, or have long been committed elsewhere, aren't kept for ever: the newest ones.
local KEPT = 50 -- drafts
local OLDEST = 365 * 24 * 60 * 60 -- seconds
do
    local folders = {}
    for folder, draft in pairs(drafts) do
        if draft.time and os.time() - draft.time > OLDEST then
            drafts[folder] = nil
        else
            folders[#folders + 1] = folder
        end
    end
    table.sort(folders, function(a, b) return (drafts[a].time or 0) > (drafts[b].time or 0) end)
    for i = KEPT + 1, #folders do drafts[folders[i]] = nil end
end
local restored = {} -- by what the text is for, "own" or "pending": the draft of the last time was looked at
-- What the new commit's text is for, as it was when the box was opened: `{ kind, head, what, prepared }`. `kind` is
-- "pending" while a merge or what was begun in a terminal waits for its commit, else "own"; `what` is "merge" or what
-- else waits, and `prepared` git's message for it, which comes later.
local openedFor

local function root() return repo.info.value and repo.info.value.root end

-- Keeps the new commit's text, whichever of the two shows; not the one git had ready, which it will have again. Under
-- what it was written for, which may have changed since, as when a merge is begun in a terminal.
local function keepDraft()
    local folder, at = root(), openedFor
    if not folder or not at or not restored[at.kind] then return end
    local now = M.amending and other or { summary = M.summary, description = M.description, prepared = prepared }
    local untouched = now.summary == now.prepared.summary and now.description == now.prepared.description
    local written = not untouched and trim(now.summary .. now.description) ~= ""
    local was = drafts[folder] or {}
    local draft = { summary = was.summary, description = was.description, pending = was.pending, time = os.time() }
    if at.kind == "pending" then
        draft.pending = written and { summary = now.summary, description = now.description, head = at.head,
                                      what = at.what, prepared = at.prepared } or nil
    else
        draft.summary, draft.description = written and now.summary or nil, written and now.description or nil
    end
    drafts[folder] = (draft.summary or draft.pending) and draft or nil
end

-- Once of each kind, when a new commit is first written: the text of the last time. For what waits, the text the user
-- wrote for it, over git's: of the same one, at the same commit, as a merge is aborted and begun again.
local function restoreDraft()
    local folder, at = root(), openedFor
    if restored[at.kind] or not folder then return end
    restored[at.kind] = true
    local draft = drafts[folder] or {}
    local text = draft
    if at.kind == "pending" then
        local pending = draft.pending or {}
        local same = pending.head == at.head and pending.what == at.what and pending.prepared == at.prepared
        text = same and pending or {}
    end
    if text.summary and trim(M.summary .. M.description) == "" then
        M.summary, M.description = text.summary, text.description or ""
        prepared = { summary = "", description = "" } -- git's, which comes later, isn't to replace it
    end
end

session.whileOpen(watch(app.state, "box", keepDraft)) -- the box was closed, or left for another one
session.whileOpen(onQuit(keepDraft))

--- Why nothing can be committed, nil if something can.
function M.obstacle()
    if changes.conflict() then return changes.conflict() end
    local other = repo.underWay()
    if other == "am" then return repo.unfinished() end -- a commit here would leave it with nothing to go on with
    if changes.count("Staged") > 0 or repo.isMerging() then return nil end
    if #changes.rows() == 0 and (other == "cherry-pick" or other == "revert") then
        return ("Nothing to commit. A %s is under way: `git %s --continue` or `git %s --skip` in a terminal goes on "
            .. "with it."):format(other, other, other)
    end
    if #changes.rows() == 0 then return "Nothing to commit: the work tree is clean." end
    return "Nothing is staged: Space stages a file, a all of them."
end

--- Why the last commit can't be amended, nil if it can.
function M.amendObstacle()
    if repo.isEmpty() then return "There is no commit to amend yet." end
    return repo.unfinished() or changes.conflict()
end

--- What will be committed: "3 files on main".
function M.what()
    local info = repo.info.value
    if not info then return "" end
    local staged = changes.count("Staged")
    if M.amending then
        if M.reading or not last then return "Reading the last commit..." end
        if info.head ~= last.id and not M.committing then
            return "The last commit is another one by now: close this, and A shows it. The text stays."
        end
        local how = ": only its message changes."
        if staged > 0 then how = (", with %s added."):format(format.count(staged, "staged file")) end
        return ("Commit %s on %s%s"):format(last.shortId, info.branch ~= "" and info.branch or "no branch", how)
    end
    local files = format.count(staged, "file")
    if repo.isMerging() then files = "The merge, " .. files end
    if info.branch == "" then return ("%s on no branch: HEAD is detached at %s"):format(files, repo.head()) end
    return ("%s on %s%s"):format(files, info.branch, info.head == "" and ", its first commit" or "")
end

--- What to know before the last commit is amended, "" for nothing.
function M.warning()
    if not M.amending or M.reading or not last then return "" end
    local out = {}
    if writtenFor then
        out[1] = ("This text was written for %s. The last commit is %s now: %s."):format(writtenFor, last.shortId,
            last.message:match("^[^\n]*"))
    end
    if last.pushed ~= "" then
        out[#out + 1] = ("%s already has it. The amended one needs a force push, which P offers."):format(last.pushed)
    end
    return table.concat(out, " ")
end

-- Whether something is at work that has to end first, which is said then. For a commit of the same kind its box shows.
local function isTaken(amending)
    if not M.committing then return repo.isTaken() end
    if M.amending == amending then box.open "commit" else tell.why(work.doing() .. ": wait for it") end
    return true
end

local function show()
    M.problem = ""
    changes.status.stale, repo.info.stale = true, true
    box.open "commit"
    commitSummary:focus()
end

--- Opens the box, or says why there is nothing to commit.
function M.open()
    if isTaken(false) then return end
    local obstacle = not staging.isBusy() and M.obstacle()
    if obstacle then return tell.why(obstacle) end
    turnTo(false)
    local at = { kind = (repo.isMerging() or repo.underWay()) and "pending" or "own",
                 head = repo.info.value and repo.info.value.head, what = repo.isMerging() and "merge" or repo.underWay() }
    openedFor = at
    -- What was written for a commit of its own comes back after what waits, and git's message comes before it. What
    -- was written for what waits comes back once git's message tells that it is the same.
    if at.kind == "own" then restoreDraft() end
    local fills = isUntouched()
    if fills then fill "" end
    if fills or at.kind == "pending" then
        local function given(text)
            if M.committing or M.amending or openedFor ~= at then return end
            at.prepared = text
            if at.kind == "pending" then restoreDraft() end
            if text and isUntouched() then fill(text) end
        end
        git:preparedMessage():next(given, function() given(nil) end) -- the message is the user's anyway
    end
    show()
end

--- Opens the box for the last commit, or says why it can't be amended.
function M.amend()
    if isTaken(true) then return end
    local obstacle = M.amendObstacle()
    if obstacle then return tell.why(obstacle) end
    turnTo(true)
    M.reading = true -- what is typed until it is there is no command
    show()
    git:lastCommit():next(function(commit)
        M.reading = false
        if not M.amending or M.committing then return end -- a new commit is written by now
        if isUntouched() or trim(M.summary .. M.description) == "" then
            fill(commit.message)
            writtenFor = nil
            if box.isOpen "commit" then commitSummary:focus() end
        elseif last.id ~= commit.id then -- what was typed isn't thrown away
            prepare(commit.message)
            writtenFor = writtenFor or last.shortId
        end
        last = commit
    end, function(text)
        M.reading = false
        if M.amending then box.close "commit" end
        tell.why(tostring(text))
    end)
end

-- Why what is in the box can't be committed, "" if it can.
local function refusal()
    if trim(M.summary) == "" then return "The summary is missing." end
    -- While what was just staged is read again the list tells the old state: git decides then, and says why not.
    if not M.amending then return not staging.isBusy() and M.obstacle() or "" end
    if isUntouched() and changes.count("Staged") == 0 and not changes.status.pending then
        return "There is nothing to amend: the message is the same, and nothing is staged."
    end
    return M.amendObstacle() or ""
end

function M.commit()
    if M.committing or M.amending and M.reading or work.isTaken() then return end
    M.problem = refusal()
    if M.problem ~= "" then return commitSummary:focus() end -- Enter left it
    M.committing = true
    local summary, description = trim(M.summary), M.description:gsub("%s+$", "")
    local message = summary .. (description ~= "" and "\n\n" .. description or "") .. "\n"
    -- An amend's message that isn't changed git keeps as it is: "". The two fields may not hold it as it was.
    if M.amending and isUntouched() then message = "" end
    local function failed(text)
        M.committing, M.problem = false, text
        box.open "commit"
        commitButton:focus() -- Enter tries again
    end
    work.run {
        doing = M.amending and "Amending" or "Committing", movesHead = true, text = message,
        ask = function() return M.amending and git:amend(last.id, message) or git:makeCommit(message) end,
        done = function(id)
            M.committing = false
            if M.amending then writtenFor = nil end
            fill ""
            box.close "commit"
            snackbar(("%s %s: %s"):format(M.amending and "Amended" or "Committed", id, summary))
            turnTo(false)
            keepDraft() -- the box may have been closed while git worked, with the text kept as if it were unfinished
        end,
        failed = failed, dropped = failed,
    }
end

return M
