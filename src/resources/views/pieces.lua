-- What the lists' lines are made of.
local cells = require "lib.cells"
local format = require "lib.format"
local look = require "lib.look"
local repo = require "lib.repo"

local M = {}

local CHANGES = {
    added = { "A", "success" }, modified = { "M", "warning" }, deleted = { "D", look.deleted },
    renamed = { "R", look.remote }, copied = { "C", look.remote }, typeChanged = { "T", "warning" },
    untracked = { "?", "success" }, conflicted = { "!", look.deleted },
}

--- The mark at the left of a list's current line.
function M.cursor(isCurrent)
    return Text { text = function() return isCurrent() and "\u{258C}" or "" end, width = look.COLUMN,
                  color = "primary" }
end

--- The letter of a change, in its color.
function M.change(change)
    local letter, color = table.unpack(CHANGES[change])
    return Text { letter, width = look.COLUMN, color = color, style = "titleSmall" }
end

--- A file's path in what the line leaves, `taken` columns less than `width()`: the name bright, the start cut first.
function M.path(file, width, taken)
    return Text { width = "fill", spans = function()
        local path = cells.clean(file.path)
        if file.oldPath ~= "" then path = cells.clean(file.oldPath) .. " \u{2192} " .. path end
        path = cells.lastPart(path, width() - taken)
        local folder, name = path:match("^(.*/)(.-)$")
        return { { folder or "", color = "onSurfaceVariant" }, name or path }
    end }
end

M.COUNTS = 13 -- columns

-- "+12", or "+123k".
local function changed(sign, n, color)
    local text = n == 0 and "" or n < 100000 and sign .. n or ("%s%dk"):format(sign, n // 1000)
    return Text { text, width = 6 * look.COLUMN, align = "end", color = color }
end

--- "+12 -3" in two columns.
function M.counts(file)
    local width = M.COUNTS * look.COLUMN
    if file.binary then return Text { "binary", width = width, align = "end", color = "onSurfaceVariant" } end
    return Row {
        spacing = look.COLUMN, width = width,
        changed("+", file.added, "success"), changed("-", file.deleted, look.deleted),
    }
end

--- "5m ago".
function M.ago(time)
    return Text { text = function() return format.ago(time) end, width = 8 * look.COLUMN, align = "end",
                  color = "onSurfaceVariant" }
end

--- A group's heading: lib/grouped.lua's `header` row.
function M.heading(header)
    local count = header.count > 0 and tostring(header.count) or ""
    return Row {
        spacing = look.COLUMN,
        Spacer { width = 0 },
        Text { header.header, style = "titleSmall", color = header.alarming and "error" or "onSurfaceVariant" },
        Text { count, color = "outline" },
    }
end

local SHORTEST = 4 -- columns of a name that is cut

local KINDS = {
    head = { "%s", function() return "primary" end }, branch = { "[%s]", function() return "primary" end },
    remote = { "{%s}", look.remote }, tag = { "<%s>", look.tag },
}

--- The names on a commit as a Text's spans, in at most `room` columns; the checked out branch is bold. Of those that
--- don't fit the count says how many there are more: "+2".
function M.labels(labels, room)
    local head = repo.head()
    local texts, used = {}, {} -- used[i]: the columns of the first i names, with a space after each
    for i, label in ipairs(labels) do
        texts[i] = KINDS[label.kind][1]:format(label.name)
        used[i] = (used[i - 1] or 0) + cells.width(texts[i]) + 1
    end
    local function more(shown) return shown < #labels and "+" .. #labels - shown or "" end
    -- As many as fit with the count of the others; the last one has no space after it.
    local shown = #labels
    while shown > 1 and used[shown] - (shown == #labels and 1 or 0) + cells.width(more(shown)) > room do
        shown = shown - 1
    end
    local counted = shown < #labels
    if shown == 1 and used[1] - (#labels == 1 and 1 or 0) + cells.width(more(1)) > room then
        -- The first one alone, cut: the subject keeps its place. Where that leaves too little of it, without the count.
        local cut = room - 1 - cells.width(more(1))
        counted = counted and cut >= SHORTEST
        texts[1] = cells.firstPart(texts[1], math.max(SHORTEST, counted and cut or room - 1))
    end
    local spans = {}
    for i = 1, shown do
        local label = labels[i]
        spans[i] = { texts[i] .. (i < #labels and " " or ""), color = KINDS[label.kind][2](),
                     bold = label.kind == "head" or label.kind == "branch" and label.name == head }
    end
    if counted then spans[#spans + 1] = { more(shown), color = "onSurfaceVariant" } end
    return spans
end

return M
