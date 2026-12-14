-- A repository without commits.
local steps = require "steps"

test("says there are no commits and no branches yet", function(t)
    steps.start(t, 120, 30)
    steps.says(t, "No commits yet")
    steps.says(t, "Nothing was committed to main so far.")
    steps.press(t, "DownArrow", "Enter", "Enter", "End", "Tab", "Escape", "F5")
    steps.says(t, "No commits yet")
    steps.press(t, "F4", "DownArrow", "Enter")
    steps.says(t, "No branches yet")
    steps.press(t, "F3")
    steps.says(t, "Untracked 2")
end)
