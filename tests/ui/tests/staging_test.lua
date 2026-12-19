-- Staging and unstaging in the list of changes.
local app = require "lib.app"
local picking = require "lib.picking"
local work = require "lib.work"
local steps = require "steps"
local s = steps.state

local function open(t, columns, rows)
    steps.start(t, columns, rows)
    steps.press(t, "F3")
end

-- What was asked of git that changes something.
local function writes() return steps.calls("stage", "unstage") end

test("Space pressed again and again stages one file after the other", function(t)
    open(t)
    steps.toFile(t, "Not staged")
    t:press("Space", "Space", "Space", "Space") -- faster than git
    steps.settle(t)
    expect(steps.section "Not staged"):eq("")
    expect(writes()):eq("stage src/app/window.cppm; stage src/search/finder.cppm; stage docs/notes.md; "
        .. "stage tests/old_test.cpp")
    expect(steps.current(t)):contains("? scratch.txt")
    steps.press(t, "Space", "Space")
    steps.saysNot(t, "Untracked")
    expect(steps.section "Staged"):contains("scratch.txt zażółć gęślą.txt")
end)

test("c right after a finds what was staged, before the list is read again", function(t)
    steps.start(t)
    fake:setFiles({ { path = "a.txt", oldPath = "", unstaged = "modified" } }, {})
    steps.press(t, "F3", "F5")
    expect(steps.section "Staged"):eq("")
    fake:hold("status")
    t:press("A")
    t:frames(2)
    t:waitUntil(function() return work.doing() == "" end, 5000, "git has staged it")
    t:press("C")
    t:frames(3)
    steps.saysNot(t, "Nothing is staged")
    expect(app.state.box):eq("commit")
    t:type("At once")
    t:press("Enter") -- the list still tells the old state: git decides
    t:frames(3)
    t:waitUntil(function() return work.doing() == "" end, 5000, "git has committed it")
    steps.saysNot(t, "Nothing is staged")
    expect(steps.calls("makeCommit")):eq("makeCommit At once\n")
    fake:release()
    steps.settle(t)
    expect(app.state.box):eq("")
end)

test("from the middle of a section it goes on below, then above", function(t)
    open(t)
    steps.toFile(t, "Not staged", "docs/notes.md")
    steps.press(t, "Space")
    expect(steps.current(t)):contains("D tests/old_test.cpp")
    steps.press(t, "Space")
    expect(steps.current(t)):contains("M src/search/finder.cppm")
end)

test("each part of a file that is changed again is on its own, and a rename has two paths", function(t)
    open(t)
    steps.toFile(t, "Staged")
    t:press("Space")
    steps.settle(t)
    expect(writes()):eq("unstage src/app/window.cppm")
    expect(steps.section "Staged"):eq("src/new_page.cppm src/search/finder.cppm")
    expect(steps.section "Not staged"):contains("src/app/window.cppm")
    expect(steps.current(t)):contains("src/new_page.cppm")
    steps.toFile(t, "Staged", "src/search/finder.cppm")
    steps.press(t, "Space")
    expect(writes()):eq("unstage src/search/finder.cppm, src/find.cppm")
    expect(steps.section "Not staged"):contains("src/find.cppm")
end)

test("A stages all but the conflicts, then unstages all", function(t)
    open(t, 100, 30)
    steps.says(t, "a stage all")
    steps.press(t, "A")
    steps.saysNot(t, "Not staged")
    steps.says(t, "Conflicts 1")
    steps.says(t, "a unstage all")
    steps.press(t, "A")
    expect(steps.section "Staged"):eq("")
    steps.says(t, "Conflicts 1")
    expect(writes()):eq("stageAll; unstageAll")
end)

-- Two changed files, and an untracked folder that is a repository of its own.
local function withRepository(t)
    steps.start(t, 100, 30)
    fake:setFiles({ { path = "a.txt", oldPath = "", unstaged = "modified" },
                    { path = "b.txt", oldPath = "", unstaged = "modified" },
                    { path = "nested/", oldPath = "", unstaged = "untracked", repository = true } }, {})
    steps.press(t, "F3", "F5")
end

test("A leaves out a repository of its own and names it, and then unstages all", function(t)
    withRepository(t)
    steps.press(t, "A")
    steps.says(t, "Not staged, as repositories of their own: nested/")
    expect(steps.section "Staged"):eq("a.txt b.txt")
    steps.says(t, "a unstage all")
    steps.press(t, "A")
    expect(steps.section "Staged"):eq("")
    expect(writes()):eq("stageAll; unstageAll")
end)

test("what waits behind A is done when a repository is left out", function(t)
    withRepository(t)
    fake:hold("stageAll")
    t:press("A")
    t:frames(2)
    t:press("C")
    t:frames(2)
    t:type("Both")
    t:press("Enter")
    t:frames(2)
    fake:release()
    steps.settle(t)
    expect(steps.calls("stageAll", "makeCommit")):eq("stageAll; makeCommit Both\n")
end)

test("a conflict is resolved once its markers are gone", function(t)
    open(t)
    steps.says(t, "Space mark resolved")
    steps.press(t, "Space")
    steps.says(t, "Conflict markers are left")
    steps.says(t, "src/merge/both.cppm still has conflict markers")
    steps.press(t, "Enter") -- Cancel
    expect(s.box):eq("")
    expect(steps.current(t)):contains("! src/merge/both.cppm")
    expect(writes()):eq("stage src/merge/both.cppm")
    fake:removeMarkers()
    steps.press(t, "Space")
    steps.saysNot(t, "Conflicts")
    expect(steps.section "Staged"):contains("src/merge/both.cppm")
end)

test("a conflict with markers left is resolved all the same, if that is meant", function(t)
    open(t)
    steps.press(t, "Space")
    steps.says(t, "Conflict markers are left")
    steps.press(t, "Tab", "Enter") -- Mark resolved
    expect(writes()):eq("stage src/merge/both.cppm; stage with markers src/merge/both.cppm")
    steps.saysNot(t, "Conflicts")
    expect(steps.section "Staged"):contains("src/merge/both.cppm")
end)

test("what git says is shown, and what waited isn't done", function(t)
    open(t)
    steps.toFile(t, "Not staged")
    fake:fail("stage src/search",
        "Unable to create 'index.lock': File exists.\n\nAnother git process seems to be running.")
    fake:hold("stage")
    t:press("Space", "Space", "Space")
    t:frames(2)
    steps.says(t, "Staging...")
    fake:release()
    steps.settle(t)
    steps.says(t, "Git couldn't stage src/search/finder.cppm")
    steps.says(t, "Another git process seems to be running.")
    expect(steps.section "Not staged"):eq("src/search/finder.cppm docs/notes.md tests/old_test.cpp")
    steps.press(t, "Space", "A", "F2") -- the box has the keys: Space is its button's
    expect(s.view):eq("changes")
    steps.press(t, "Escape")
    steps.saysNot(t, "Another git process")
    fake:mend()
    steps.press(t, "Space")
    expect(steps.section "Not staged"):eq("src/search/finder.cppm docs/notes.md")
end)

test("a long answer scrolls", function(t)
    open(t, 60, 16)
    steps.toFile(t, "Not staged")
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
    steps.clickHint(t, picking.verb())
    steps.settle(t)
    expect(steps.section "Staged"):contains("docs/notes.md") -- a part of it
    expect(steps.section "Not staged"):contains("docs/notes.md")
    expect(s.changes):eq("diff")
end)
