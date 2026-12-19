-- The selected commit: its message and facts and its files, a row each, and the selected file's diff.
local app = require "lib.app"
local commits = require "lib.commits"
local cursor = require "lib.cursor"
local diff = require "lib.diff"
local format = require "lib.format"
local loader = require "lib.loader"
local look = require "lib.look"
local message = require "lib.message"
local place = require "lib.place"

local M = {}

-- { text, title? }, { label, text or labels, oneLine? }, { total } or { file }
local function rowsOf(details, width)
    local commit, rows = details.commit, {}
    local function add(row) rows[#rows + 1] = row end
    add { text = commit.subject, title = true }
    add { text = "" }
    add { label = "Author", text = ("%s <%s>"):format(commit.author, commit.email), oneLine = true }
    add { label = "Date", text = format.date(commit.time) }
    add { label = "Commit", text = commit.id, oneLine = true }
    if #commit.parents > 1 and not commits.hasStashes() then -- how git keeps one is of no interest
        local parents = {}
        for i, id in ipairs(commit.parents) do parents[i] = id:sub(1, #commit.shortId) end
        add { label = "Merges", text = table.concat(parents, " ") }
    end
    if #commit.labels > 0 then add { label = "On", labels = commit.labels } end
    add { text = "" }
    local body = details.body:gsub("%s+$", "")
    if body ~= "" then
        for _, line in ipairs(message(body, width)) do add { text = line } end
        add { text = "" }
    end
    if details.note ~= "" then
        for _, line in ipairs(message(details.note, width)) do add { text = line } end
        add { text = "" }
    end
    local added, deleted = 0, 0
    for _, file in ipairs(details.files) do added, deleted = added + file.added, deleted + file.deleted end
    add { total = #details.files, added = added, deleted = deleted }
    for _, file in ipairs(details.files) do add { file = file } end
    return rows
end

local rows, width = {}, 0

-- Makes the rows again, for another width or what a reload brought: the same file stays selected, wherever it is now.
local function rebuild()
    local was, index = M.cursor.item(), M.cursor.index
    rows = rowsOf(M.details.value, width)
    local now = rows[index]
    local file = was and was.file and was.file.path
    if not now or file and not (now.file and now.file.path == file) then
        place.keep(M.cursor, function(row) return row.file and row.file.path == file end, index)
    end
end

-- While the list has the keys, the message shows its start; moving brings the file into view.
local function showStart()
    if app.state.commits == "list" and M.cursor.list then M.cursor.list:scrollToTop() end
end

--- The message's lines for the pane's width: every frame.
function M.fit()
    local now = look.width("commits", "commit") - 2 -- the mark, and as much at the end
    if now == width then return end
    width = now
    if not M.details.value then return end
    rebuild()
    showStart()
end

M.details = loader.new {
    key = function()
        local commit = (look.shows("commits", "commit") or look.shows("commits", "diff")) and commits.current()
        return commit and commit.id or nil
    end,
    wait = function() return app.state.commits == "list" and diff.MOVING or 0 end,
    ask = function() return git:commit(commits.current().id) end,
    done = function(details, again)
        if again then return rebuild() end
        rows = rowsOf(details, width)
        M.toFiles()
        showStart()
    end,
}
function M.rows() return rows end
M.cursor = cursor.row(M.rows)

-- Whether what there is, is of the selected commit: the one before still shows while the next one is read.
local function isRead()
    local commit = commits.current()
    return commit ~= nil and M.details.valueKey == commit.id
end

--- Whether the selected commit's files aren't known yet.
function M.isUnread() return commits.current() ~= nil and not isRead() and not M.details.error end

function M.hasFiles() return isRead() and #M.details.value.files > 0 end
function M.toFiles() M.cursor.find(function(row) return row.file end, 1) end

--- The selected file, or nil.
---@return table?
function M.file()
    local row = isRead() and M.cursor.item()
    return row and row.file or nil
end

M.diff = diff.new {
    key = function()
        local file = look.shows("commits", "diff") and M.file()
        return file and M.details.value.commit.id .. "\0" .. file.path or nil
    end,
    ask = function() return git:commitDiff(M.details.value.commit.id, M.file().path) end,
}

return M
