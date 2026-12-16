-- The box a new branch is named in.
local box = require "lib.box"
local line = require "lib.line"
local look = require "lib.look"
local new_branch = require "lib.new_branch"
local dialog = require "views.dialog"
local long_text = require "views.long_text"

local FIXED = 10 -- rows of the box beside what git said

local function close() box.close "branch" end

return dialog("branch", {
    title = "New branch", spacing = 0,
    Shortcut { "Enter", hint = "create", priority = line.priority "enter" }, -- the name's
    Shortcut { "Tab", hint = "next", priority = line.priority "next" }, -- the fields'
    Text { text = function() return "At " .. new_branch.from end, width = "fill", color = "onSurfaceVariant" },
    Text { "Name", color = "onSurfaceVariant" },
    TextField { id = "branchName", width = "fill", text = bind(new_branch, "name"), onAccepted = new_branch.make,
                onCanceled = close, readOnly = function() return new_branch.making end },
    long_text { box = "branch", state = new_branch, key = "problem", color = "error", columns = look.boxRoom,
                rows = function() return look.boxRows() - FIXED end },
    actions = {
        Button { "Cancel", variant = "text", onClicked = close },
        Button { "Create", enabled = function() return not new_branch.making end, onClicked = new_branch.make },
    },
})
