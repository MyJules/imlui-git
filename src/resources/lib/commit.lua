-- The selected commit: its message and facts and its files, a row each, and the selected file's diff.
local app = require "lib.app"
local commits = require "lib.commits"
local cursor = require "lib.cursor"
local diff = require "lib.diff"
local format = require "lib.format"
local loader = require "lib.loader"
local look = require "lib.look"

local M = {}

-- { text, title? }, { label, text or labels, oneLine? }, { total } or { file }
local function rowsOf(details)
    local commit, rows = details.commit, {}
    local function add(row) rows[#rows + 1] = row end
    add { text = commit.subject, title = true }
    add { text = "" }
    add { label = "Author", text = ("%s <%s>"):format(commit.author, commit.email), oneLine = true }
    add { label = "Date", text = format.date(commit.time) }
    add { label = "Commit", text = commit.id, oneLine = true }
    if #commit.parents > 1 then
        local parents = {}
        for i, id in ipairs(commit.parents) do parents[i] = id:sub(1, #commit.shortId) end
        add { label = "Merges", text = table.concat(parents, " ") }
    end
    if #commit.labels > 0 then add { label = "On", labels = commit.labels } end
    add { text = "" }
    local body = details.body:gsub("%s+$", "")
    if body ~= "" then
        for line in (body .. "\n"):gmatch("(.-)\r?\n") do add { text = line } end
        add { text = "" }
    end
    local added, deleted = 0, 0
    for _, file in ipairs(details.files) do added, deleted = added + file.added, deleted + file.deleted end
    add { total = #details.files, added = added, deleted = deleted }
    for _, file in ipairs(details.files) do add { file = file } end
    return rows
end

local rows = {}
M.details = loader.new {
    key = function()
        local commit = look.shows("commits", "commit") and commits.current()
        return commit and commit.id or nil
    end,
    wait = function() return app.state.commits == "list" and diff.MOVING or 0 end,
    ask = function() return git:commit(commits.current().id) end,
    done = function(details, again)
        rows = rowsOf(details)
        if again then return end
        M.toFiles()
        -- The message shows first; moving brings the file into view.
        if app.state.commits == "list" and M.cursor.list then M.cursor.list:positionViewAtBeginning() end
    end,
}
function M.rows() return rows end
M.cursor = cursor.row(M.rows)

function M.hasFiles() return M.details.value ~= nil and #M.details.value.files > 0 end
function M.toFiles() M.cursor.find(function(row) return row.file end, 1) end

--- The selected file, or nil. Not one of the commit before, which still shows while the next one is read.
function M.file()
    local row = M.details.key == M.details.valueKey and M.cursor.item()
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
