-- HEAD on a commit, not on a branch.
local steps = require "steps"

test("the header has the commit", function(t)
    steps.start(t)
    expect(steps.line(t, 1)):contains("sample  detached at 77f9988")
    expect(steps.current(t)):contains("77f9988 HEAD <v2.4.0>")
    steps.press(t, "F4")
    steps.saysNot(t, "* main")
end)
