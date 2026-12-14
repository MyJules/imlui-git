-- A file's diff: the lines' numbers, then the lines, added ones green and deleted ones red. Those longer than the screen
-- move sideways.
local app = require "lib.app"
local cells = require "lib.cells"
local look = require "lib.look"
local pane = require "views.pane"
local row = require "views.row"

local s = app.state

local SIGNS = { added = "+", deleted = "-", context = " " }
local COLORS = {
    added = look.added, deleted = look.deleted,
    hunk = function() return "primary" end, note = function() return "onSurfaceVariant" end,
    context = function() return "onSurface" end,
}

--- d.view; d.diff: a lib.diff; d.source: the loader of its files; d.file(): the file it is of; d.which(): a word on
--- which of its diffs it is; d.mark(index): for a diff with a current line, the sign at the left of a line.
return function(d)
    local function width() return look.width(d.view, "diff") end

    -- Both numbers where there is room, else the one the line has.
    local function numbers(line)
        local digits = math.max(3, #tostring(d.diff.highest or 0))
        local form = "%" .. digits .. "s "
        local old, new = line.oldLine or "", line.newLine or ""
        if line.kind == "hunk" or line.kind == "note" then old, new = "", "" end
        if width() < 70 then return form:format(new ~= "" and new or old) end
        return form:format(old) .. form:format(new)
    end

    local lines = { view = d.view, part = "diff", cursor = d.diff.cursor }
    local function diffLine(line, index)
        local text = cells.clean(line.text)
        local sign, color = SIGNS[line.kind], COLORS[line.kind]
        if line.kind == "hunk" then text = text == "" and "\u{22EF}" or "\u{22EF} " .. text end
        local function spans()
            return { { d.mark and d.mark(index) or "", color = "primary" }, { numbers(line), color = "outline" },
                     { sign and sign .. cells.from(text, s.column) or text, color = color() } }
        end
        local content = Text { width = "fill", spans = spans }
        return d.mark and row(lines, index, { content }) or content
    end

    local function shown()
        local file = d.file()
        return file and d.diff.value and d.diff.shows() and d.diff.value or nil
    end

    return pane {
        view = d.view, part = "diff", cursor = d.diff.cursor, loader = d.diff, source = d.source, itemHeight = 16,
        model = d.diff.lines, delegate = diffLine,
        title = function()
            local file = d.file()
            return file and cells.lastPart(cells.clean(file.path), width() - 17) or "Diff"
        end,
        note = function()
            if s.column > 0 then return ("from column %d"):format(s.column + 1) end
            return d.which and d.which() or ""
        end,
        message = function()
            local diff = shown()
            if not d.file() then return "No file selected", "" end
            if diff and diff.binary then return "A binary file", "There are no lines to show." end
            if #d.diff.lines() == 0 then return "No lines changed", "Only the file's name or its mode did, or it is empty." end
        end,
    }
end
