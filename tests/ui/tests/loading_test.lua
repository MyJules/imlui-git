-- What is asked from git, when, and what shows meanwhile.
local commits = require "lib.commits"
local steps = require "steps"

-- The calls since the last time whose name starts with `start`.
local function calls(start)
    local out = {}
    for _, call in ipairs(fake:calls()) do
        if call:sub(1, #start) == start then out[#out + 1] = call end
    end
    return out
end

test("the next commits come as the end gets near, once each", function(t)
    steps.start(t)
    steps.says(t, "200+")
    expect(calls "log"):eq { "log  '' 0+200" }
    steps.press(t, "End")
    expect(calls "log"):eq { "log  '' 200+200" }
    expect(#commits.rows()):eq(400)
    steps.press(t, "End", "End")
    expect(calls "log"):eq { "log  '' 400+200" }
    expect(#commits.rows()):eq(437)
    steps.press(t, "End", "UpArrow", "End")
    expect(calls "log"):eq {}
    expect(steps.current(t)):contains("97fd9fb")
    steps.says(t, "437")
    steps.saysNot(t, "437+")
end)

test("commits made meanwhile don't show the ones after them twice", function(t)
    steps.start(t)
    fake:addCommits(3)
    steps.press(t, "End")
    local seen = {}
    for _, commit in ipairs(commits.rows()) do
        expect(seen[commit.id]):eq(nil)
        seen[commit.id] = true
    end
    expect(#commits.rows()):eq(397)
end)

test("scrolling with the mouse loads them too", function(t)
    steps.start(t)
    t:scroll("commits_list", 60)
    steps.settle(t)
    expect(#commits.rows()):eq(400)
end)

test("a page that doesn't come says so, and F5 asks again", function(t)
    steps.start(t)
    fake:fail "log  '' 200"
    steps.press(t, "End")
    steps.says(t, "The rest didn't load: F5")
    expect(#commits.rows()):eq(200)
    fake:mend()
    steps.press(t, "F5")
    expect(#commits.rows()):eq(400)
end)

test("moving quickly asks only for the commit it stops at", function(t)
    steps.start(t, 120, 30)
    calls ""
    for _ = 1, 10 do t:press("DownArrow") end
    expect(calls "commit"):eq {}
    steps.settle(t)
    expect(calls "commit"):eq { "commit 10" }
    steps.says(t, "Ada Lovelace <ada@example.com>")
end)

test("on a narrow screen a commit is asked for when it is opened", function(t)
    steps.start(t)
    steps.press(t, "DownArrow", "DownArrow")
    expect(calls "commit"):eq {}
    steps.press(t, "Enter")
    expect(calls "commit"):eq { "commit 2" }
end)

test("an old answer never replaces a newer one", function(t)
    steps.start(t, 120, 30)
    fake:hold "commit 1"
    t:press("DownArrow")
    t:wait(150)
    t:frames(2)
    expect(calls "commit"):contains("commit 1")
    steps.press(t, "DownArrow")
    steps.says(t, "Bo <bo@example.com>")
    fake:release()
    t:wait(100)
    t:frames(10)
    steps.says(t, "Bo <bo@example.com>")
    steps.saysNot(t, "Zoë Müller <zoe@example.com>")
end)

test("Loading shows only once it takes noticeable time, in the same place", function(t)
    steps.start(t, 120, 30)
    local before = steps.line(t, 3)
    fake:hold "commit"
    t:press("DownArrow")
    t:wait(200)
    t:frames(1)
    steps.saysNot(t, "Loading...")
    steps.says(t, "Ada Lovelace <ada@example.com>") -- the one before, for a moment
    t:wait(300)
    t:frames(2)
    steps.says(t, "Loading...")
    steps.saysNot(t, "Ada Lovelace <ada@example.com>")
    expect(steps.line(t, 3)):eq(before)
    expect(steps.line(t, -1)):contains("Ctrl+Q quit")
    fake:release()
    steps.settle(t)
    steps.says(t, "Zoë Müller <zoe@example.com>")
end)

test("what fails says why, and the next one shows", function(t)
    steps.start(t, 120, 30)
    fake:fail "commit 1"
    steps.press(t, "DownArrow")
    steps.says(t, "Git didn't answer")
    steps.says(t, "fatal: the index file is locked")
    steps.says(t, "F5 asks again.")
    steps.press(t, "DownArrow")
    steps.says(t, "Bo <bo@example.com>")
    steps.press(t, "UpArrow")
    steps.says(t, "Git didn't answer")
    fake:mend()
    steps.press(t, "F5")
    steps.says(t, "Zoë Müller <zoe@example.com>")
end)

test("F5 keeps the place: the same commit, wherever it is now", function(t)
    steps.start(t)
    steps.press(t, "DownArrow", "DownArrow", "PageDown")
    expect(steps.current(t)):contains("83a12e3")
    fake:addCommits(3)
    steps.press(t, "F5")
    expect(commits.cursor.index):eq(24)
    expect(steps.current(t)):contains("83a12e3")
    steps.press(t, "Home")
    steps.says(t, "New commit 3")
end)

test("F5 keeps the commit's file, whatever its labels are now", function(t)
    steps.start(t)
    steps.press(t, "Enter", "DownArrow")
    expect(steps.current(t)):contains("src/app/window.cppm")
    steps.says(t, "[main]")
    fake:addCommits(1)
    steps.press(t, "F5")
    steps.saysNot(t, "[main]")
    expect(steps.current(t)):contains("src/app/window.cppm")
end)

test("F5 far down keeps the commits that were loaded", function(t)
    steps.start(t)
    steps.press(t, "End")
    local id = commits.current().id
    calls ""
    steps.press(t, "F5")
    expect(calls "log"):eq { "log  '' 0+400" }
    expect(commits.current().id):eq(id)
end)

test("a reload that fails keeps what was there and says why", function(t)
    steps.start(t)
    fake:fail "log"
    steps.press(t, "F5")
    steps.says(t, "[main]")
    steps.says(t, "fatal: the index file is locked")
    fake:mend()
    steps.press(t, "F5")
    steps.saysNot(t, "fatal")
end)

test("Enter twice goes to the diff, also before the commit's files are there", function(t)
    steps.start(t)
    fake:hold "commit"
    t:press("Enter", "Enter")
    t:frames(2)
    steps.saysNot(t, "No file selected")
    t:wait(400)
    steps.says(t, "Loading...")
    fake:release()
    steps.settle(t)
    steps.settle(t)
    steps.says(t, "// of docs/getting-started.md")
end)

test("a reload isn't forgotten when one goes elsewhere and back before it is there", function(t)
    local function setText(text) fake:setDiff("a.txt", "@@ 1\n+" .. text, false) end
    steps.start(t, 120, 30)
    fake:setFiles({ { path = "a.txt", oldPath = "", unstaged = "modified" },
                    { path = "b.txt", oldPath = "", unstaged = "modified" } }, {})
    setText "older"
    steps.press(t, "F3", "F5")
    steps.says(t, "+older")
    setText "newer"
    fake:hold "workdiff"
    t:press("F5")
    t:frames(2)
    t:press("Down")
    t:frames(2)
    t:press("Up")
    t:frames(2)
    fake:release()
    steps.settle(t)
    steps.says(t, "+newer")

    steps.press(t, "F2")
    fake:addCommits(1)
    fake:hold "log"
    t:press("F5")
    t:frames(2)
    t:press("Slash")
    t:frames(2)
    t:type("x")
    t:frames(2)
    t:press("Escape")
    t:frames(2)
    fake:release()
    steps.settle(t)
    steps.says(t, "New commit 1")
end)
