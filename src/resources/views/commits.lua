-- The commits, the selected one, and the selected file's diff.
local app = require "lib.app"
local pieces = require "views.pieces"
local commit = require "lib.commit"
local commits = require "lib.commits"
local diff = require "views.diff"
local format = require "lib.format"
local look = require "lib.look"
local pane = require "views.pane"
local repo = require "lib.repo"
local row = require "views.row"

local s = app.state
local list = { view = "commits", part = "list", cursor = commits.cursor }
local details = { view = "commits", part = "commit", cursor = commit.cursor }

local function listWidth() return look.width("commits", "list") end
local function detailsWidth() return look.width("commits", "commit") end

local function commitLine(item, index)
    return row(list, index, {
        Text { item.shortId, color = "onSurfaceVariant" },
        Text { spans = function() return pieces.labels(item.labels, listWidth() // 3) end, visible = #item.labels > 0 },
        Text { item.subject, width = "fill" },
        Text { item.author, color = "onSurfaceVariant",
               width = function() return (listWidth() >= 90 and 18 or 12) * look.COLUMN end,
               visible = function() return listWidth() >= 76 end },
        Text { text = function() return format.ago(item.time) end, width = 8 * look.COLUMN, align = "end", color = "onSurfaceVariant" },
    })
end

local function count()
    local shown = #commits.rows()
    if commits.nextPage.error then return "The rest didn't load: F5" end
    if commits.nextPage.slow then return "loading more..." end
    return shown > 0 and shown .. (commits.more and "+" or "") or ""
end

local listPane = pane {
    view = "commits", part = "list", cursor = commits.cursor, loader = commits.page, itemHeight = look.ROW,
    model = commits.rows, delegate = commitLine,
    header = Row {
        spacing = look.COLUMN, visible = function() return s.searching end,
        Text { " Search", style = "titleSmall", color = "primary" },
        TextField {
            id = "searchField", width = "fill", placeholderText = "Words in the message, or an author", text = bind(s, "search"),
            arrowKeys = true,
            onArrowPressed = function(_, way)
                local by = ({ up = -1, down = 1 })[way]
                if by then commits.cursor.move(by) end
            end,
            onAccepted = function() s.searching = false end,
            onCanceled = commits.endSearch,
        },
        Text { text = count, color = "onSurfaceVariant" },
    },
    titleShows = function() return not s.searching end,
    title = function()
        local what = s.ref == "" and "Commits" or s.ref == commits.STASHES and "Stashes" or "Commits of " .. s.ref
        return s.search == "" and what or ("%s with \"%s\""):format(what, s.search)
    end,
    note = count,
    message = function()
        if #commits.rows() > 0 then return nil end
        if repo.isEmpty() and s.ref == "" then
            return "No commits yet", ("Nothing was committed to %s so far."):format(repo.head())
        end
        if s.search == "" then
            if s.ref == commits.STASHES then return "No stashes", "z in Changes puts aside what isn't committed." end
            return "No commits", ""
        end
        return "No match", ("No message and no author has \"%s\" in it. Esc ends the search."):format(s.search)
    end,
}

-- The file lines are one line each, the message's as many as it takes.
local function detailsLine(item, index)
    if item.file then
        return row(details, index, {
            pieces.change(item.file.change),
            pieces.path(item.file, detailsWidth, pieces.COUNTS + 5),
            pieces.counts(item.file),
        })
    end
    local content
    if item.total then
        content = Text { spans = function()
            return { { item.total == 0 and "No files changed" or format.count(item.total, "file"), bold = true },
                     { item.added > 0 and "  +" .. item.added or "", color = look.added() },
                     { item.deleted > 0 and "  -" .. item.deleted or "", color = look.deleted() } }
        end }
    elseif item.labels then
        content = Text { spans = function() return pieces.labels(item.labels, 1000) end, wrap = true }
    else
        content = Text { item.text, wrap = not item.oneLine, width = item.oneLine and "fill" or nil, style = item.title and "titleMedium" or nil }
    end
    return Row {
        spacing = 0, align = "top",
        onPressedChanged = function(_, pressed)
            if not pressed then return end
            app.toPart("commits", "commit")
            commit.cursor.to(index)
        end,
        Text { text = function() return commit.cursor.index == index and "\u{258C}" or "" end, width = look.COLUMN, color = "primary" },
        Text { item.label or "", width = 8 * look.COLUMN, color = "onSurfaceVariant", visible = item.label ~= nil },
        content,
    }
end

return {
    listPane,
    pane {
        view = "commits", part = "commit", cursor = commit.cursor, loader = commit.details,
        model = commit.rows, delegate = detailsLine,
        title = function() return s.ref == commits.STASHES and "Stash" or "Commit" end,
        note = function() return "" end,
        message = function()
            if not commits.current() and not commits.page.pending then return "No commit selected", "" end
        end,
    },
    diff { view = "commits", diff = commit.diff, source = commit.details, file = commit.file },
}
