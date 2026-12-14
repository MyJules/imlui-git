-- HEAD on a commit, not on a branch.
local steps = require "steps"

test("the header has the commit", function(t)
    steps.start(t)
    expect(steps.line(t, 1)):contains("sample  detached at 77f9988")
    expect(steps.current(t)):contains("77f9988 HEAD <v2.4.0>")
    steps.press(t, "F4")
    steps.saysNot(t, "* main")
end)

test("a commit on no branch says so", function(t)
    steps.start(t, 60, 16)
    fake:removeMarkers()
    steps.press(t, "F3", "Space", "C")
    steps.says(t, "4 files on no branch: HEAD is detached at 77f9988")
    t:type("On its own")
    steps.press(t, "Enter", "F2")
    expect(steps.line(t, 3)):contains("On its own")
end)
