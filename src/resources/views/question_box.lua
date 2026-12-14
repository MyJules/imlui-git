-- A question: what is asked, maybe a choice, and the answers.
local app = require "lib.app"
local long_text = require "views.long_text"
local look = require "lib.look"
local question = require "lib.question"

local FIXED = 7 -- rows of the box beside the text and the choices

local function close() if app.state.box == "question" then app.state.box = "" end end

local function answer(i)
    return Button {
        id = "questionAnswer" .. i,
        text = function() return question.answers[i] and question.answers[i].text or "" end,
        visible = function() return question.answers[i] ~= nil end,
        onClicked = function() question.answer(i) end,
    }
end

return Dialog {
    title = function() return question.title end, spacing = 0,
    width = function() return look.boxColumns() * 8 end,
    open = function() return app.state.box == "question" end,
    onClosed = close,
    long_text.new { box = "question", state = question, key = "text", columns = look.boxRoom,
                    rows = function() return look.boxRows() - FIXED - #question.choices end },
    Repeater {
        model = function() return question.choices end,
        delegate = function(choice, i)
            return RadioButton { choice, checked = function() return question.chosen == i end,
                                 onClicked = function() question.chosen = i end }
        end,
    },
    actions = { Button { "Cancel", id = "questionCancel", variant = "text", onClicked = close }, answer(1), answer(2) },
}
