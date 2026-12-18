-- A folder's repositories: a line for each, beside it the changed files of the current one, and the line of keys.
local cells = require "lib.cells"
local format = require "lib.format"
local line = require "lib.line"
local look = require "lib.look"
local keys = require "lib.repos_keys"
local list = require "lib.repos"
local session = require "lib.session"
local help_box = require "views.help_box"
local shortcuts = require "views.keys"
local pieces = require "views.pieces"
local problem_box = require "views.problem_box"
local question_box = require "views.question_box"

-- In columns:
local WIDE = 110 -- with room for the current one's files
local SHARE = 0.6 -- the list's then
local NAME, APART, STATE = 20, 7, 22 -- the most of a name; the widths of "↑12 ↓3" and "12 changed, 2 conflicts"
local BRANCH = 12 -- what a branch's name keeps of the line when the news is long
local GAP = 3 -- between the list and the files, with the line in it

session.whileOpen(list.watch())

local cursor = keys.cursor
local function wide() return look.columns() >= WIDE end
local function listColumns() return wide() and math.floor(look.columns() * SHARE) or look.columns() end

local function nameColumns()
    local longest = 4
    for _, repo in ipairs(list.lines()) do longest = math.max(longest, cells.width(repo.name)) end
    return math.min(NAME, longest)
end

-- What a line says of the files: "3 changed", "3 changed, 1 conflict", "rebase, 2 conflicts", "clean"; and of the
-- stashes, where there is room: "clean, 2 stashed".
local function stateOf(repo)
    local conflicts = repo.conflicts > 0 and format.count(repo.conflicts, "conflict")
    local text, color = "clean", "outline"
    if repo.waits ~= "" then
        text, color = repo.waits .. (conflicts and ", " .. conflicts or " under way"), "error"
    elseif conflicts then
        text, color = ("%d changed, %s"):format(repo.changed, conflicts), "error"
    elseif repo.changed > 0 then
        text, color = repo.changed .. " changed", "onSurface"
    end
    local stashed = ("%s, %d stashed"):format(text, repo.stashes)
    if repo.stashes > 0 and cells.width(stashed) <= STATE then text = stashed end
    return text, color
end

-- How far its branch is from the upstream: "↑2 ↓1", "gone"; "new" for one that isn't on the remote yet.
local function apartOf(repo)
    if repo.remote and repo.branch ~= "" and repo.upstream == "" then return "new" end
    return format.apart(repo)
end

-- git's words without the word for how bad it is: "fatal: not a git repository" is "not a git repository".
local GRAVITY = { "fatal: ", "error: ", "warning: " }
local function plain(text)
    for _, word in ipairs(GRAVITY) do
        if text:sub(1, #word) == word then return text:sub(#word + 1) end
    end
    return text
end

-- What is done to it, or what came of that.
local OUTCOMES = { done = "success", left = "warning", failed = "error", none = "onSurfaceVariant" }
local function newsOf(repo)
    if repo.doing ~= "" then
        return repo.progress ~= "" and ("%s: %s"):format(repo.doing, repo.progress) or repo.doing .. "...", "warning"
    end
    return plain(repo.result), OUTCOMES[repo.outcome] or "onSurfaceVariant"
end

local function row(repo, index)
    local function current() return cursor.index == index end
    local name = Text { cells.firstPart(cells.clean(repo.name), NAME), width = function()
        return (nameColumns() + 1) * look.COLUMN
    end, style = "titleSmall", color = list.isQuiet(repo) and "onSurfaceVariant" or "onSurface" }
    local content
    if not repo.known then
        content = { name, Text { "", width = "fill" } }
    elseif repo.problem ~= "" then
        -- In a few words: what git said is beside the list.
        local short = plain(repo.problem):match("^(.-)[:(]") or plain(repo.problem)
        content = { name, Text { cells.clean((short:gsub("%s+$", ""))), width = "fill", color = "error" } }
    else
        local state, stateColor = stateOf(repo)
        local news, newsColor = newsOf(repo)
        local detached = repo.branch == ""
        local branch = cells.clean(detached and "detached at " .. repo.head:sub(1, 8) or repo.branch)
        news = cells.clean(news)
        -- The branch and the news share what the other columns leave: the branch keeps a few columns at least.
        local function room() return listColumns() - nameColumns() - APART - STATE - 6 end
        local function newsColumns()
            if news == "" then return 0 end
            local forBranch = math.min(cells.width(branch), BRANCH)
            return math.max(4, math.min(cells.width(news), room() - forBranch - 1))
        end
        content = {
            name,
            Text { width = "fill", text = function()
                return cells.firstPart(branch, math.max(BRANCH, room() - newsColumns() - 1))
            end, color = detached and "warning" or "primary" },
            Text { text = function() return cells.firstPart(news, newsColumns()) end, color = newsColor,
                   visible = news ~= "" },
            Text { apartOf(repo), width = APART * look.COLUMN, color = "warning" },
            Text { state, width = STATE * look.COLUMN, color = stateColor },
        }
    end
    content.spacing, content.width = look.COLUMN, "fill"
    return Box {
        height = look.ROW,
        onPressedChanged = function(_, pressed)
            if not pressed or keys.isAnyBoxOpen() then return end
            if current() then list.open() else cursor.to(index) end
        end,
        Rectangle { width = "fill", height = look.ROW, visible = current, color = "primaryContainer" },
        Row { spacing = 0, pieces.cursor(current), Row(content) },
    }
end

local rows = ListView {
    id = "repos_list", height = "fill", spacing = 0, itemHeight = look.ROW, model = list.lines, delegate = row,
}
cursor.list = rows

-- Beside the list: what the current one's last fetch, pull or push failed with, or its changed files.
local function sideColumns() return look.columns() - listColumns() - GAP end
local function sideRows()
    local repo = list.current()
    if not repo or not repo.known then return {} end
    local out = {}
    local function say(text, color)
        for _, wrapped in ipairs(cells.wrap(cells.clean(text), sideColumns() - 2)) do
            out[#out + 1] = { text = wrapped, color = color }
        end
    end
    if repo.problem ~= "" then
        say(repo.problem, "error")
        return out
    end
    if repo.detail ~= "" then
        for text in (repo.detail:gsub("%s+$", "") .. "\n"):gmatch("(.-)\n") do say(text, "error") end
        out[#out + 1] = { text = "" }
    end
    local files = list.files(repo)
    for _, file in ipairs(files) do out[#out + 1] = { file = file } end
    if repo.changed > #files then
        out[#out + 1] = { text = ("and %d more"):format(repo.changed - #files), color = "onSurfaceVariant" }
    end
    if repo.changed == 0 then out[#out + 1] = { text = "Nothing to commit", color = "onSurfaceVariant" } end
    return out
end

local side = Column {
    spacing = 0, height = "fill", visible = wide,
    width = function() return sideColumns() * look.COLUMN end,
    Text { text = function()
        local repo = list.current()
        return repo and " " .. cells.firstPart(cells.clean(repo.name), sideColumns() - 2) or ""
    end, style = "titleSmall", color = "onSurfaceVariant" },
    ListView {
        id = "repos_files", height = "fill", spacing = 0, itemHeight = look.ROW, model = sideRows,
        delegate = function(item)
            if not item.file then return Text { " " .. item.text, color = item.color } end
            return Row {
                spacing = look.COLUMN,
                Spacer { width = 0 },
                pieces.change(item.file.unstaged or item.file.staged),
                pieces.path(item.file, sideColumns, 4),
            }
        end,
    },
}

local function gap() return Spacer { height = look.ROW, visible = look.roomy } end

local function news()
    if list.doing() == "" then return "" end
    if list.stopping() then return " Stopping... " end
    return (" %s all... "):format(list.doing())
end

local function title()
    local spans = {
        { " " .. cells.clean(repos.folder) .. "  ", bold = true },
        { (format.count(#list.all(), "repository"):gsub("ys$", "ies")), color = "onSurfaceVariant" },
    }
    if list.state.hiding then
        spans[#spans + 1] = { (", %d hidden"):format(list.hidden()), color = "onSurfaceVariant" }
    end
    return spans
end

return Column {
    height = "fill", spacing = 0,
    Column {
        height = "fill", spacing = 0,
        shortcuts(keys.all),
        Text { width = "fill", spans = title },
        gap(),
        Row {
            spacing = look.COLUMN, height = "fill", align = "start",
            Column {
                spacing = 0, height = "fill", width = function() return listColumns() * look.COLUMN end,
                Text { " Repositories", style = "titleSmall", color = "primary" },
                rows,
            },
            Divider { orientation = "vertical", height = "fill", visible = wide },
            side,
        },
        gap(),
        Row {
            spacing = 0, height = look.ROW,
            Text { text = news, color = "warning" },
            KeyHints { width = "fill" },
        },
    },
    question_box,
    problem_box,
    help_box,
}
