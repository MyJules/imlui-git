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
