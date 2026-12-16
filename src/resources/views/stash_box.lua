-- The box changes are put aside in.
local box = require "lib.box"
local line = require "lib.line"
local look = require "lib.look"
local stashing = require "lib.stashing"
local dialog = require "views.dialog"
local long_text = require "views.long_text"

local MARK = 4 -- columns before a radio button's text

local function close() box.close "stash" end
local function isFree() return not stashing.making end
-- On a small screen a problem takes the place of the texts.
local function showsTexts() return stashing.problem == "" or look.roomy() end
local function problemRows()
    local others = 10 + #stashing.parts + (stashing.asksForUntracked() and 1 or 0) - (showsTexts() and 0 or 2)
    return look.boxRows() - others
end

return dialog("stash", {
    title = "Stash", spacing = 0,
    Shortcut { "Enter", hint = "stash", priority = line.priority "enter" }, -- the message's
    Shortcut { "Tab", hint = "next", priority = line.priority "next" }, -- the fields'
    Text { text = stashing.what, width = "fill", wrap = true, color = "onSurfaceVariant", visible = showsTexts },
    Text { "Message, if it needs one", color = "onSurfaceVariant", visible = showsTexts },
    TextField { id = "stashMessage", width = "fill", text = bind(stashing, "message"), onAccepted = stashing.make,
                onCanceled = close, readOnly = function() return stashing.making end },
    Repeater {
        model = function() return stashing.parts end,
        delegate = function(part)
            return RadioButton { text = function() return stashing.nameOf(part, look.boxRoom() - MARK) end,
                                 checked = function() return stashing.part == part end, enabled = isFree,
                                 onClicked = function() stashing.choose(part) end }
        end,
    },
    Checkbox { "Untracked files too", id = "stashUntracked", checked = bind(stashing, "untracked"), enabled = isFree,
               visible = stashing.asksForUntracked },
    long_text { box = "stash", state = stashing, key = "problem", color = "error", columns = look.boxRoom,
                rows = problemRows },
    actions = {
        Button { "Cancel", variant = "text", onClicked = close },
        Button { "Stash", id = "stashButton", enabled = isFree, onClicked = stashing.make },
    },
})
