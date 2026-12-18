-- What fits in terminals of different sizes.
local steps = require "steps"

local function resize(t, columns, rows)
    t:resize(columns * 8, rows * 16)
    steps.settle(t)
end

-- Every line is in the screen, the keys on the last one.
local function whole(t, rows)
    local _, lines = t:screen():gsub("\n", "")
    expect(lines):le(rows)
    expect(steps.line(t, 1)):contains("sample  main  ↑2 ↓1")
    expect(steps.line(t, 1)):contains("F4 Branches")
    expect(steps.line(t, rows)):contains("Ctrl+Q quit")
    expect(#steps.line(t, rows)):gt(0)
end

test("wide: the list and the details, then the details and the diff", function(t)
    steps.start(t, 120, 30)
    whole(t, 30)
    steps.says(t, "Commits")
    steps.says(t, "Ada Lovelace <ada@example.com>")
    steps.press(t, "Enter")
    steps.saysNot(t, "200+")
    steps.says(t, "Ada Lovelace <ada@example.com>")
    steps.says(t, "// of docs/getting-started.md")
end)

test("80 x 24 and 60 x 16: one part at a time, all reachable", function(t)
    for _, size in ipairs { { 80, 24 }, { 60, 16 } } do
        local columns, rows = table.unpack(size)
        steps.start(t, columns, rows)
        whole(t, rows)
        steps.saysNot(t, "<ada@example.com>")
        steps.press(t, "Enter")
        whole(t, rows)
        expect(steps.current(t)):contains("docs/getting-started.md")
        steps.press(t, "Enter")
        whole(t, rows)
        steps.says(t, "public:")
        steps.press(t, "Escape", "Escape")
        for _, key in ipairs { "F3", "F4", "F2" } do
            steps.press(t, key)
            whole(t, rows)
        end
    end
end)

test("narrow, the branch shows before the folder's name, and the tabs are their keys", function(t)
    local pieces = require "views.pieces"
    steps.start(t, 50, 16)
    local first = steps.line(t, 1)
    expect(first):contains("main")
    expect(first):contains("F2")
    expect(first:find("Commits", 1, true)):eq(nil)
    steps.start(t, 80, 24)
    expect(steps.line(t, 1)):contains("F2 Commits")

    -- One long name on a commit leaves the subject its room.
    local spans = pieces.labels({ { kind = "remote", name = ("dependabot/npm/"):rep(4) } }, 26)
    expect(#spans):eq(1)
    expect(#spans[1][1] <= 26 + 3):eq(true) -- the ellipsis is three bytes
end)

test("a resize keeps the part with the keys and the current line in view", function(t)
    steps.start(t, 120, 40)
    steps.press(t, "PageDown")
    local line = steps.current(t):match("%x+")
    resize(t, 60, 16)
    expect(steps.current(t)):contains(line)
    steps.press(t, "Enter", "Enter")
    resize(t, 130, 30)
    steps.says(t, "2 files")
    steps.says(t, "// of src/app/window.cppm")
    expect(steps.state.commits):eq("diff")
    resize(t, 40, 10) -- too small to be nice, but nothing breaks
    steps.says(t, "public:")
end)
