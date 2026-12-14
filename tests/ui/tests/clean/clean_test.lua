-- A work tree without changes.
local steps = require "steps"

test("says there is nothing to commit", function(t)
    steps.start(t, 120, 30)
    steps.press(t, "F3", "DownArrow", "Enter", "Tab")
    steps.says(t, "Nothing to commit")
    steps.says(t, "The work tree is clean.")
    expect(steps.state.changes):eq("files")
end)
