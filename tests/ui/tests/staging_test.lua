-- Staging and unstaging in the list of changes.
local changes = require "lib.changes"
local steps = require "steps"
local s = steps.state

local function open(t, columns, rows)
    steps.start(t, columns, rows)
    steps.press(t, "F3")
end

-- The section's files, one after the other.
local function section(title)
    local out = {}
    for _, row in ipairs(changes.rows()) do
        if row.section == title then out[#out + 1] = row.path end
    end
    return table.concat(out, " ")
end

local function to(t, title, path)
    changes.cursor.find(function(row) return row.section == title and (not path or row.path == path) end)
    t:frames(2)
end

-- What was asked of git that changes something.
local function writes()
    local out = {}
    for _, call in ipairs(fake:calls()) do
        if call:find("stage", 1, true) == 1 or call:find("unstage", 1, true) == 1 then out[#out + 1] = call end
    end
    return table.concat(out, "; ")
end

test("Space pressed again and again stages one file after the other", function(t)
    open(t)
    to(t, "Not staged")
    t:press("Space", "Space", "Space", "Space") -- faster than git
    steps.settle(t)
    expect(section "Not staged"):eq("")
    expect(writes()):eq("stage src/app/window.cppm; stage src/search/finder.cppm; stage docs/notes.md; stage tests/old_test.cpp")
    expect(steps.current(t)):contains("? scratch.txt")
    steps.press(t, "Space", "Space")
    steps.saysNot(t, "Untracked")
    expect(section "Staged"):contains("scratch.txt zażółć gęślą.txt")
end)

test("from the middle of a section it goes on below, then above", function(t)
    open(t)
    to(t, "Not staged", "docs/notes.md")
    steps.press(t, "Space")
    expect(steps.current(t)):contains("D tests/old_test.cpp")
    steps.press(t, "Space")
    expect(steps.current(t)):contains("M src/search/finder.cppm")
end)

test("each part of a file that is changed again is on its own, and a rename has two paths", function(t)
    open(t)
    to(t, "Staged")
    t:press("Space")
    steps.settle(t)
    expect(writes()):eq("unstage src/app/window.cppm")
    expect(section "Staged"):eq("src/new_page.cppm src/search/finder.cppm")
    expect(section "Not staged"):contains("src/app/window.cppm")
    expect(steps.current(t)):contains("src/new_page.cppm")
    to(t, "Staged", "src/search/finder.cppm")
    steps.press(t, "Space")
    expect(writes()):eq("unstage src/search/finder.cppm, src/find.cppm")
    expect(section "Not staged"):contains("src/find.cppm")
end)

test("A stages all but the conflicts, then unstages all", function(t)
    open(t, 100, 30)
    steps.says(t, "a stage all")
    steps.press(t, "A")
    steps.saysNot(t, "Not staged")
    steps.says(t, "Conflicts 1")
    steps.says(t, "a unstage all")
    steps.press(t, "A")
    expect(section "Staged"):eq("")
    steps.says(t, "Conflicts 1")
    expect(writes()):eq("stageAll; unstageAll")
end)

test("a conflict is resolved once its markers are gone", function(t)
    open(t)
    steps.says(t, "Space mark resolved")
    steps.press(t, "Space")
    steps.says(t, "src/merge/both.cppm still has conflict markers")
    expect(steps.current(t)):contains("! src/merge/both.cppm")
    fake:removeMarkers()
    steps.press(t, "Space")
    steps.saysNot(t, "Conflicts")
    expect(section "Staged"):contains("src/merge/both.cppm")
end)

test("what git says is shown, and what waited isn't done", function(t)
    open(t)
    to(t, "Not staged")
    fake:fail("stage src/search", "Unable to create 'index.lock': File exists.\n\nAnother git process seems to be running.")
    fake:hold("stage")
    t:press("Space", "Space", "Space")
    t:frames(2)
    steps.says(t, "Staging...")
    fake:release()
    steps.settle(t)
    steps.says(t, "Git couldn't stage src/search/finder.cppm")
    steps.says(t, "Another git process seems to be running.")
    expect(section "Not staged"):eq("src/search/finder.cppm docs/notes.md tests/old_test.cpp")
    steps.press(t, "Space", "A", "F2") -- the box has the keys: Space is its button's
    expect(s.view):eq("changes")
    steps.press(t, "Escape")
    steps.saysNot(t, "Another git process")
    fake:mend()
    steps.press(t, "Space")
    expect(section "Not staged"):eq("src/search/finder.cppm docs/notes.md")
end)

test("a long answer scrolls", function(t)
    open(t, 60, 16)
    to(t, "Not staged")
    local lines = {}
    for i = 1, 40 do lines[i] = "line " .. i end
    fake:fail("stage", table.concat(lines, "\n"))
    steps.press(t, "Space")
    steps.says(t, "line 1")
    steps.saysNot(t, "line 40")
    steps.says(t, "PgUp PgDn show the rest")
    steps.press(t, "PageDown", "PageDown", "PageDown", "PageDown", "PageDown", "PageDown", "PageDown", "PageDown")
    steps.says(t, "line 40")
    expect(steps.line(t, 16)):contains("Ctrl+Q quit")
end)

test("the mouse does it on the line of keys, beside the diff too", function(t)
    open(t, 120, 30)
    t:click { text = "docs/notes.md" }
    steps.press(t, "Enter")
    t:click { textContains = "Space" }
    steps.settle(t)
    expect(section "Staged"):contains("docs/notes.md") -- a part of it
    expect(section "Not staged"):contains("docs/notes.md")
    expect(s.changes):eq("diff")
end)
