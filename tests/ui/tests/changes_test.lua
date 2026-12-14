-- The work tree.
local steps = require "steps"
local s = steps.state

test("conflicts, staged, not staged and untracked files apart", function(t)
    steps.start(t)
    steps.press(t, "F3")
    for _, text in ipairs { "Conflicts 1", "Staged 3", "Not staged 4", "Untracked 2", "! src/merge/both.cppm",
                            "R src/find.cppm → src/search/finder.cppm", "M src/search/finder.cppm",
                            "D tests/old_test.cpp", "? zażółć gęślą.txt" } do
        steps.says(t, text)
    end
end)

test("a file that is staged and changed again has both diffs", function(t)
    steps.start(t)
    steps.press(t, "F3", "DownArrow", "Enter")
    steps.says(t, "// of what is staged")
    steps.press(t, "Escape", "DownArrow", "DownArrow", "DownArrow")
    expect(steps.current(t)):contains("M src/app/window.cppm")
    steps.press(t, "Enter")
    steps.says(t, "// of what isn't")
    steps.says(t, "not staged")
end)

test("F5 keeps the file, and its diff where it was", function(t)
    steps.start(t)
    steps.press(t, "F3", "DownArrow", "DownArrow", "Enter")
    steps.press(t, "PageDown")
    steps.saysNot(t, "export class Window")
    fake:changeFiles()
    steps.press(t, "F5")
    steps.saysNot(t, "export class Window")
    steps.press(t, "Escape")
    steps.says(t, "A a_first.txt")
    expect(steps.current(t)):contains("src/new_page.cppm")
end)

test("the files are asked for again on each visit", function(t)
    steps.start(t)
    steps.press(t, "F3", "F2")
    fake:changeFiles()
    steps.press(t, "F3")
    steps.says(t, "a_first.txt")
end)

test("wide, the diff follows the file", function(t)
    steps.start(t, 120, 30)
    steps.press(t, "F3")
    steps.says(t, "// of what isn't")
    steps.press(t, "DownArrow")
    steps.says(t, "// of what is staged")
    expect(s.changes):eq("files")
end)
