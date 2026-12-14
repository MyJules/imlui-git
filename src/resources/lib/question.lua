-- A question in a box.
local app = require "lib.app"

local M = state { title = "", text = "", choices = {}, chosen = 1, answers = {} }

--- q.title, q.text; q.choices: what to choose one of, with q.chosen its first; q.answers: { text, run(choice) } each,
--- beside Cancel; q.first: the one Enter takes, nil for Cancel.
function M.ask(q)
    M.title, M.text, M.answers = q.title, q.text, q.answers
    M.choices, M.chosen = q.choices or {}, q.chosen or 1
    app.state.box = "question"
    local first = { questionAnswer1, questionAnswer2 }
    (first[q.first] or questionCancel):focus()
end

function M.answer(i)
    app.state.box = ""
    M.answers[i].run(M.choices[M.chosen])
end

return M
