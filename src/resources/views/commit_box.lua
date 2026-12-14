-- The box a commit is written in.
local app = require "lib.app"
local cells = require "lib.cells"
local long_text = require "views.long_text"
local look = require "lib.look"
local writing = require "lib.writing"

local LONG = 72 -- characters that lists of commits have room for
local FIXED = 10 -- rows of the box beside what is said first, the description and what git said
local LOW = 20 -- rows of the box that are too few for all of it

local function isOpen() return app.state.box == "commit" end
local function close() if isOpen() then app.state.box = "" end end

-- Escape in a field takes back what was typed there. Here it closes the box, and the text stays for the next time.
local function field(name, props)
    local text, before, changed = "", "", -1
    props.text = bind(writing, name)
    props.readOnly = function() return writing.committing or writing.amending and writing.reading end
    props.onTextChanged = function(_, now)
        text, before, changed = now, text, ui.time()
    end
    props.onCanceled = function()
        if changed == ui.time() then writing[name], text = before, before end
        close()
    end
    return props
end

-- On a low screen what git said takes its place.
local function warning()
    return writing.problem ~= "" and look.boxRows() < LOW and "" or writing.warning()
end

-- The rows for the description and for what git said. A low screen has none left for the description then.
local function share()
    local room = look.boxRows() - FIXED - #cells.wrap(writing.what(), look.boxRoom())
    if warning() ~= "" then room = room - #cells.wrap(warning(), look.boxRoom()) end
    if writing.committing then return math.min(8, room - 1), 0 end
    if writing.problem == "" then return math.min(8, room), 0 end
    if room < 8 then return 0, room end -- its heading's row is for long_text's last one
    return 3, room - 4
end
local function hasDescription() return share() > 0 end



local summary = TextField(field("summary", { id = "commitSummary", width = "fill", onAccepted = writing.commit }))

local length = Text {
    text = function() return cells.width(writing.summary) .. " characters, " .. LONG .. " fit in most lists" end,
    visible = function() return cells.width(writing.summary) > LONG end, color = "onSurfaceVariant",
}

return Dialog {
    title = function() return writing.amending and "Amend the last commit" or "Commit" end, spacing = 0,
    width = function() return look.boxColumns() * 8 end,
    open = isOpen, onClosed = close,
    Text { text = writing.what, color = "onSurfaceVariant", width = "fill", wrap = true },
    Text { text = warning, color = "error", width = "fill", wrap = true,
           visible = function() return warning() ~= "" end },
    Row { spacing = 16, Text { "Summary", width = "fill", color = "onSurfaceVariant" }, length },
    summary,
    Text { "Description", color = "onSurfaceVariant", visible = hasDescription },
    TextArea(field("description", {
        id = "commitDescription",
        width = "fill", visible = hasDescription, height = function() return math.max(1, (share())) * 16 end,
    })),
    long_text.new { box = "commit", state = writing, key = "problem", color = "error",
                    columns = look.boxRoom, rows = function() return select(2, share()) end },
    Text { text = function() return writing.amending and "Git is amending..." or "Git is committing..." end, color = "primary",
           visible = function() return writing.committing end },
    actions = {
        Button { text = function() return writing.committing and "Close" or "Cancel" end, variant = "text", onClicked = close },
        Button { text = function() return writing.amending and "Amend" or "Commit" end, id = "commitButton",
                 enabled = function() return not writing.committing end, onClicked = writing.commit },
    },
}
