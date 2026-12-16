-- A question: what is asked, maybe a choice, and the answers.
local box = require "lib.box"
local line = require "lib.line"
local look = require "lib.look"
local question = require "lib.question"
local dialog = require "views.dialog"
local long_text = require "views.long_text"

local FIXED = 7 -- rows of the box beside the text and the choices

local function close() box.close "question" end

local function textOf(i) return function() return question.answers[i] and question.answers[i].text or "" end end
local function isThere(i) return function() return question.answers[i] ~= nil end end
local function take(i) return function() question.answer(i) end end

return dialog("question", {
    title = function() return question.title end, spacing = 0,
    Shortcut { "Tab", hint = "next", priority = line.priority "next" }, -- the choices and the answers
    long_text { box = "question", state = question, key = "text", columns = look.boxRoom,
                rows = function() return look.boxRows() - FIXED - #question.choices end },
    Repeater {
        model = function() return question.choices end,
        delegate = function(choice, i)
            return RadioButton { choice, checked = function() return question.chosen == i end,
                                 onClicked = function() question.chosen = i end }
        end,
    },
    actions = {
        Button { "Cancel", id = "questionCancel", variant = "text", onClicked = close },
        Button { id = "questionAnswer1", text = textOf(1), visible = isThere(1), onClicked = take(1) },
        Button { id = "questionAnswer2", text = textOf(2), visible = isThere(2), onClicked = take(2) },
    },
})
