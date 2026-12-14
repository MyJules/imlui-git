-- The help: every key, at every size.
local help = require "lib.help"
local steps = require "steps"

test("? shows every key, and ?, F1 and Esc close it", function(t)
    for _, size in ipairs { { 100, 40 }, { 80, 24 }, { 60, 16 } } do
        steps.start(t, table.unpack(size))
        steps.says(t, "? help")
        for _, key in ipairs { "Shift+Slash", "F1", "Escape" } do
            steps.press(t, "Shift+Slash")
            steps.says(t, "\u{250C}\u{2500} Keys")
            steps.says(t, "Search the commits")
            steps.press(t, key)
            steps.saysNot(t, "\u{250C}\u{2500} Keys")
        end
        steps.press(t, "F1")
        local seen = ""
        for _ = 1, 60 do
            seen = seen .. t:screen()
            t:press("DownArrow")
            t:frames(2)
        end
        for _, part in ipairs(help.parts) do
            expect(#part):gt(0)
            expect(seen):contains(part.title)
            for _, entry in ipairs(part) do expect(seen):contains(entry.key .. " ") end
        end
        expect(seen):contains("commit  ") -- the end of the last line, which wraps on a small screen
        steps.press(t, "Home")
        steps.says(t, "Search the commits")
        steps.press(t, "Escape")
    end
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
