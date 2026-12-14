-- Branches and tags, and the commits of one.
local steps = require "steps"
local s = steps.state

test("branches, remote ones and tags apart, the checked out one first", function(t)
    steps.start(t)
    steps.press(t, "F4")
    for _, text in ipairs { "Branches 4", "Remote branches 2", "Tags 11", "↑2 ↓1", "↓12", "v2.4.0" } do
        steps.says(t, text)
    end
    expect(steps.current(t)):contains("* main")
end)

test("Enter shows a branch's commits, Escape goes back to HEAD's where they were", function(t)
    steps.start(t)
    steps.press(t, "DownArrow", "DownArrow", "DownArrow")
    steps.press(t, "F4", "DownArrow", "Enter")
    expect(s.view):eq("commits")
    steps.says(t, "Commits of feature/search")
    steps.says(t, "Esc back to HEAD")
    expect(steps.current(t)):contains("[feature/search]")
    steps.press(t, "Enter", "Escape") -- a step at a time
    steps.says(t, "Commits of feature/search")
    steps.press(t, "Escape")
    steps.saysNot(t, "Commits of")
    expect(steps.current(t)):contains("Merge branch 'topic-1'")
end)

test("HEAD's place is found again far down too", function(t)
    steps.start(t)
    steps.press(t, "End", "End")
    local line = steps.current(t)
    steps.press(t, "F4", "DownArrow", "Enter", "Escape")
    expect(steps.current(t)):eq(line)
end)

test("a search in a branch ends before the branch does", function(t)
    steps.start(t)
    steps.press(t, "F4") -- the list has to be there for the next ones
    steps.press(t, "DownArrow", "Enter", "Slash")
    t:type("fix")
    steps.settle(t)
    steps.press(t, "Enter")
    steps.says(t, "Commits of feature/search with \"fix\"")
    steps.press(t, "Escape")
    steps.says(t, "Commits of feature/search  ")
    steps.press(t, "Escape")
    expect(s.ref):eq("")
end)

test("the checked out branch is HEAD", function(t)
    steps.start(t)
    steps.press(t, "F4", "Enter")
    expect(s.view):eq("commits")
    expect(s.ref):eq("")
end)

test("moving passes over the headings", function(t)
    steps.start(t)
    steps.press(t, "F4", "DownArrow", "DownArrow", "DownArrow")
    expect(steps.current(t)):contains("release")
    steps.press(t, "DownArrow")
    expect(steps.current(t)):contains("origin/main")
    steps.press(t, "UpArrow")
    expect(steps.current(t)):contains("release")
    steps.press(t, "End", "Home")
    expect(steps.current(t)):contains("main")
    steps.says(t, "Branches 4")
end)
