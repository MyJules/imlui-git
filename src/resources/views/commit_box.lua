-- The box a commit is written in.
local box = require "lib.box"
local cells = require "lib.cells"
local line = require "lib.line"
local look = require "lib.look"
local writing = require "lib.writing"
local dialog = require "views.dialog"
local long_text = require "views.long_text"

local LONG = 72 -- characters that lists of commits have room for
-- In rows:
local FIXED = 10 -- of the box beside what is said first, the description and what git said
local LOW = 20 -- a box in which not all of it has room
local DESCRIPTION, SHORT = 8, 3 -- the description, and what is left of it beside what git said

local function close() box.close "commit" end

local function isReadOnly() return writing.committing or writing.amending and writing.reading end

-- Escape in a field takes back what was typed there. Here it closes the box, and the text stays for the next time: what
-- was taken back in the same frame is put in again. `name`: the field's in lib/writing.lua. Returns its onTextChanged
-- and its onCanceled.
local function keeping(name)
    local text, before, changed = "", "", -1
    return function(_, now)
        text, before, changed = now, text, ui.time()
    end, function()
        if changed == ui.time() then writing[name], text = before, before end
        close()
    end
end

-- On a low screen what git said takes its place.
local function warning()
    return writing.problem ~= "" and look.boxRows() < LOW and "" or writing.warning()
end

-- The rows for the description and for what git said. A low screen has none left for the description then.
local function share()
    local room = look.boxRows() - FIXED - #cells.wrap(writing.what(), look.boxRoom())
    if warning() ~= "" then room = room - #cells.wrap(warning(), look.boxRoom()) end
    if writing.committing then return math.min(DESCRIPTION, room - 1), 0 end
    if writing.problem == "" then return math.min(DESCRIPTION, room), 0 end
    if room < DESCRIPTION then return 0, room end -- its heading's row is for long_text's last one
    return SHORT, room - SHORT - 1
end
local function hasDescription() return share() > 0 end

local summaryChanged, summaryCanceled = keeping "summary"
local summary = TextField {
    id = "commitSummary", width = "fill", text = bind(writing, "summary"), readOnly = isReadOnly,
    onTextChanged = summaryChanged, onCanceled = summaryCanceled, onAccepted = writing.commit,
}

local descriptionChanged, descriptionCanceled = keeping "description"
local description = TextArea {
    id = "commitDescription", width = "fill", text = bind(writing, "description"), readOnly = isReadOnly,
    height = function() return math.max(1, (share())) * look.ROW end, visible = hasDescription,
    onTextChanged = descriptionChanged, onCanceled = descriptionCanceled,
}

local length = Text {
    text = function() return cells.width(writing.summary) .. " characters, " .. LONG .. " fit in most lists" end,
    visible = function() return cells.width(writing.summary) > LONG end, color = "onSurfaceVariant",
}

return dialog("commit", {
    title = function() return writing.amending and "Amend the last commit" or "Commit" end, spacing = 0,
    Shortcut { "Enter", hint = function() return writing.amending and "amend (Summary)" or "commit (Summary)" end,
               priority = line.priority "enter" }, -- the summary's
    Shortcut { "Tab", hint = "next", priority = line.priority "next" }, -- the fields'
    Text { text = writing.what, color = "onSurfaceVariant", width = "fill", wrap = true },
    Text { text = warning, color = "error", width = "fill", wrap = true,
           visible = function() return warning() ~= "" end },
    Row { spacing = 2 * look.COLUMN, Text { "Summary", width = "fill", color = "onSurfaceVariant" }, length },
    summary,
    Text { "Description", color = "onSurfaceVariant", visible = hasDescription },
    description,
    long_text { box = "commit", state = writing, key = "problem", color = "error",
                columns = look.boxRoom, rows = function() return select(2, share()) end },
    Text { text = function() return writing.amending and "Git is amending..." or "Git is committing..." end,
           color = "primary", visible = function() return writing.committing end },
    actions = {
        Button { text = function() return writing.committing and "Close" or "Cancel" end, variant = "text",
                 onClicked = close },
        Button { text = function() return writing.amending and "Amend" or "Commit" end, id = "commitButton",
                 enabled = function() return not writing.committing end, onClicked = writing.commit },
    },
})
