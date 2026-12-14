-- Git that answers nothing.
local steps = require "steps"

test("every view says why, and nothing breaks", function(t)
    steps.start(t)
    steps.says(t, "No repository")
    for _, key in ipairs { "F3", "F4", "F2" } do
        steps.press(t, key, "DownArrow", "End", "Enter", "Tab")
        steps.says(t, "Git didn't answer")
        steps.says(t, "fatal: not a git repository (or any of the parent directories): .git")
    end
end)
