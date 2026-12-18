-- A work tree without changes.
local steps = require "steps"

test("says there is nothing to commit, in the middle", function(t)
    for _, columns in ipairs { 130, 80, 60 } do
        steps.start(t, columns, 24)
        steps.press(t, "F3", "DownArrow", "Enter", "Tab")
        expect(steps.state.changes):eq("files")
        local pane = columns == 130 and 54 or columns
        for _, text in ipairs { "Nothing to commit", "The work tree is clean." } do
            local before = t:screen():match("\n( *)" .. text)
            expect(math.abs(#before - (pane - #text) / 2)):le(1)
        end
    end
end)

test("a revert that waits with nothing changed says how it goes on", function(t)
    steps.start(t, 100, 24)
    fake:setUnderWay("revert")
    steps.press(t, "F3", "F5")
    steps.says(t, "Changes, in a revert")
    steps.says(t, "`git revert --continue` in a terminal goes on.")
    steps.press(t, "C")
    steps.says(t, "Nothing to commit. A revert is under way")
end)

test("there is nothing to commit", function(t)
    steps.start(t)
    steps.press(t, "F3", "Space", "A")
    steps.saysNot(t, "c commit")
    steps.press(t, "C")
    steps.says(t, "Nothing to commit: the work tree is clean.")
end)
