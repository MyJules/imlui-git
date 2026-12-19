-- The help: every key, at every size.
local help = require "lib.help"
local steps = require "steps"

test("? shows every key, and ?, F1 and Esc close it", function(t)
    for _, size in ipairs { { 100, 40 }, { 80, 24 }, { 60, 16 } } do
        steps.start(t, table.unpack(size))
        steps.says(t, "? help")
        for _, key in ipairs { "Shift+Slash", "F1", "Escape" } do
            steps.press(t, "Shift+Slash")
            steps.says(t, "\u{250C}\u{2500} Keys \u{00B7} imlui git " .. git.version)
            steps.says(t, "Search the commits")
            steps.press(t, key)
            steps.saysNot(t, "\u{250C}\u{2500} Keys")
        end
        steps.press(t, "F1")
        local seen, before = "", nil
        while t:screen() ~= before do -- down to the end
            before = t:screen()
            seen = seen .. before
            t:press("DownArrow")
            t:frames(2)
        end
        for _, part in ipairs(help.parts) do
            expect(#part):gt(0)
            expect(seen):contains(part.title)
            for _, key in ipairs(part) do
                if key.description then expect(seen):contains(help.typed(key) .. " ") end
            end
        end
        expect(seen):contains("commit  ") -- the end of the last line, which wraps on a small screen
        steps.press(t, "Home")
        steps.says(t, "Search the commits")
        steps.press(t, "Escape")
    end
end)

test("the version is the app's", function()
    expect(git.version:match("^%d+%.%d+%.%d+$")):eq(git.version)
end)

test("the app's keys rest while the help shows, and ? is typed in a search", function(t)
    steps.start(t)
    local before = steps.current(t)
    steps.press(t, "Shift+Slash", "J", "J", "F3")
    steps.says(t, "\u{250C}\u{2500} Keys")
    steps.press(t, "Escape")
    expect(steps.current(t)):eq(before)
    steps.says(t, "Commits")
    steps.press(t, "Slash")
    t:type("why?")
    steps.settle(t)
    steps.saysNot(t, "\u{250C}\u{2500} Keys")
    expect(steps.state.search):eq("why?")
    steps.press(t, "F1")
    steps.says(t, "\u{250C}\u{2500} Keys")
end)

test("every line of the help shows whole, the last one too", function(t)
    for _, columns in ipairs { 100, 80, 70, 60, 50 } do
        steps.start(t, columns, 16)
        steps.press(t, "F1", "Home")
        for _ = 1, #help.rows() - help.height() do
            local at = help.view.list.firstVisibleIndex
            for line in (t:screen(help.view.list) .. "\n"):gmatch("(.-)\n") do
                local row = help.rows()[at]
                expect(line, ("line %d at %d columns"):format(at, columns)):contains(row.title or row.what or "")
                at = at + 1
            end
            expect(at - help.view.list.firstVisibleIndex):eq(help.height())
            steps.press(t, "DownArrow")
        end
        steps.press(t, "Escape")
    end
end)
