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

local KINDS = {
    head = { "%s", function() return "primary" end }, branch = { "[%s]", function() return "primary" end },
    remote = { "{%s}", look.remote }, tag = { "<%s>", look.tag },
}

--- The names on a commit as a Text's spans, in at most `room` columns; the checked out branch is bold.
function M.labels(labels, room)
    local spans, used = {}, 0
    local head = repo.head()
    for i, label in ipairs(labels) do
        local form, color = table.unpack(KINDS[label.kind])
        local text = form:format(label.name)
        local width = cells.width(text) + 1
        if used + width > room and #spans > 0 then
            spans[#spans + 1] = { "+" .. #labels - i + 1, color = "onSurfaceVariant" }
            break
        end
        if width > room then -- the first one alone: the subject keeps its place
            text = cells.firstPart(text, math.max(4, room - 1))
            width = cells.width(text) + 1
        end
        used = used + width
        spans[#spans + 1] = { text .. (i < #labels and " " or ""), color = color(),
                              bold = label.kind == "head" or label.kind == "branch" and label.name == head }
    end
    return spans
end

return M
