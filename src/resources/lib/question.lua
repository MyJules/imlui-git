-- A question in a box.
local app = require "lib.app"
local box = require "lib.box"
local tell = require "lib.tell"
local work = require "lib.work"

local M = state { title = "", text = "", choices = {}, chosen = 1, answers = {} }

--- q.title, q.text; q.choices: what to choose one of, with q.chosen its first; q.answers: { text, run(choice) } each,
--- beside Cancel; q.first: the one Enter takes, nil for Cancel.
function M.ask(q)
    M.title, M.text, M.answers = q.title, q.text, q.answers
    M.choices, M.chosen = q.choices or {}, q.chosen or 1
    box.open "question"
    local first = { questionAnswer1, questionAnswer2 }
    (first[q.first] or questionCancel):focus()
end

--- Asks whether to do something. q.title, q.text; q.answer: what the button says that does it; q.job: for lib/work.lua;
--- q.byEnter: whether Enter alone does it too, for what loses nothing.
function M.confirm(q)
    M.ask {
        title = q.title, text = q.text, first = q.byEnter and 1 or nil,
        answers = { { text = q.answer, run = function() work.start(q.job) end } },
    }
end

-- Where the user is. `about()`: a text for what the question is about, as the name of the selected branch.
local function place(about)
    local s = app.state
    return table.concat({ s.box, s.view, s[s.view], tostring(s.searching), about and about() or "" }, "\0")
end

--- Calls ask(value) with the value of `future`, or says why there is none. Not when the user has gone elsewhere by then:
--- the question would take the keys that are meant for something else, and Enter answers it.
function M.after(future, about, ask)
    local was = place(about)
    future:next(function(value)
        if place(about) == was then ask(value) end
    end, function(problem) tell.why(tostring(problem)) end)
end

--- Whether a question may show now, as it would take the keys from what is typed.
function M.canAsk() return not box.isAnyOpen() and not app.state.searching end

function M.answer(i)
    box.close "question"
    M.answers[i].run(M.choices[M.chosen])
end

return M
