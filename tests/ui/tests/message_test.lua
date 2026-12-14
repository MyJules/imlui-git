-- A commit's message in panes of different widths, and other text of one.
local format = require "lib.format"
local message = require "lib.message"
local steps = require "steps"

local function lines(text, columns) return table.concat(message(text, columns), "\n") end

test("a paragraph wider than the pane is joined, then wrapped", function()
    local text = "one two three four\nfive six seven\n\neight"
    expect(lines(text, 18)):eq(text) -- it fits
    expect(lines(text, 14)):eq("one two three\nfour five six\nseven\n\neight")
end)

test("list items wrap under their text, each on its own", function()
    expect(lines("The parts:\n- one two three\n  four\n- five\n  * six seven eight\n    nine", 12))
        :eq("The parts:\n- one two\n  three four\n- five\n  * six\n    seven\n    eight\n    nine")
    expect(lines("10. one two three\n    four", 12)):eq("10. one two\n    three\n    four")
    expect(lines("\u{2022} one two three\nfour", 11)):eq("\u{2022} one two\n  three\n  four")
end)

test("code, quotes and trailers aren't joined", function()
    for _, text in ipairs { "    let a = 1\n    let b", "```\nlet a = 1 + 2\n- b\n```", "> one two three\n> four",
                            "Fix: one two\nFixes: #12", "Closes #1\nSigned-off-by: A\nCo-authored-by: B" } do
        expect(lines(text, 60)):eq(text)
        local wrapped = lines(text, 10)
        for _, start in ipairs { "let b", "- b", "> four", "Fixes: ", "Signed-", "Co-auth" } do
            local _, before = text:gsub("\n *" .. start:gsub("%p", "%%%0"), "")
            local _, after = wrapped:gsub("\n *" .. start:gsub("%p", "%%%0"), "")
            expect(after):eq(before)
        end
    end
    expect(lines("    a  b = 1", 8)):eq("    a  b\n    = 1")
end)

test("what has no space to break at is cut, between whole characters", function()
    expect(lines("https://example.com/a", 10)):eq("https://ex\nample.com/\na")
    expect(lines("幅の広い文字です", 7)):eq("幅の広\nい文字\nです")
end)

test("the message follows the pane's width", function(t)
    steps.start(t, 60, 24)
    steps.press(t, "DownArrow", "DownArrow", "Enter")
    steps.says(t, "The watcher told of a change before the file was whole, so\n half of it was read; it waits until "
        .. "nothing more comes\n now.\n")
    steps.says(t, " - A folder that is renamed while it is read is read again,\n   with what was in it before\n"
        .. " - Short\n")
    local file = steps.current(t)
    expect(file):contains("src/app/window.cppm")
    t:resize(80 * 8, 24 * 16)
    steps.settle(t)
    steps.says(t, "before the file was whole, so half of it\n was read; it waits")
    expect(steps.current(t):match("%S+ %S+")):eq(file:match("%S+ %S+"))
end)

test("a date the system doesn't know is still shown", function()
    expect(format.date(999999999999999999)):eq("@999999999999999999, now")
end)

test("wide characters in a pane that is almost too narrow", function()
    expect(lines(" 幅の", 2)):eq(" \n幅\nの")
end)
