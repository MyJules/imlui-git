-- HEAD on a branch without commits, in a repository that has some.
local steps = require "steps"

test("the other branches are there, and their commits", function(t)
    steps.start(t)
    steps.says(t, "Nothing was committed to fresh so far.")
    steps.press(t, "F4")
    steps.says(t, "Branches 4")
    steps.press(t, "DownArrow", "Enter")
    steps.says(t, "Commits of feature/search")
    expect(steps.current(t)):contains("[feature/search]")
end)
