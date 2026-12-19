-- Quitting while the repository is changed.
local app = require "lib.app"
local work = require "lib.work"
local steps = require "steps"

local quits = 0
ui.quit = function() quits = quits + 1 end

-- With "Staging" at work and a commit that waits behind it.
local function open(t, columns, rows)
    steps.start(t, columns, rows)
    fake:setFiles({ { path = "a.txt", oldPath = "", staged = "modified" },
                    { path = "b.txt", oldPath = "", unstaged = "modified" } }, {})
    steps.press(t, "F3", "F5")
    steps.press(t, "End")
    fake:hold("stage")
    t:press("Space")
    t:frames(2)
    t:press("C")
    t:frames(2)
    t:type("Wanted")
    t:press("Enter")
    t:frames(2)
    fake:calls()
end

test("Ctrl+Q quits at once when nothing is done", function(t)
    steps.start(t)
    steps.press(t, "Ctrl+Q")
    expect(quits):eq(1)
end)

for _, key in ipairs { "Ctrl+Q", "Ctrl+C" } do
    test("what was asked for is done before the app quits with " .. key, function(t)
        open(t, 60, 16)
        t:press(key)
        t:frames(3)
        expect(quits):eq(0)
        steps.says(t, "Quitting after this: Staging...")
        steps.says(t, "Ctrl+Q quit now")
        fake:release()
        steps.settle(t)
        expect(quits):eq(1)
        expect(steps.calls()):contains("makeCommit Wanted")
    end)
end

test("Ctrl+Q again quits at once, and what waited for its turn is said in the terminal", function(t)
    open(t)
    t:press("Ctrl+Q")
    t:frames(2)
    expect(git.undone):eq("")
    t:press("Ctrl+Q")
    t:frames(2)
    expect(quits):eq(1)
    -- "Staging" is at work: git has it, and says itself what becomes of it.
    expect(git.undone):eq("Not done before the app was quit: Committing\n\nThe message was:\n\nWanted\n")
    fake:release()
end)

test("the app stays when a change fails, and says why", function(t)
    open(t)
    fake:fail("makeCommit", "pre-commit: 2 tests fail")
    t:press("Ctrl+Q")
    t:frames(2)
    fake:release()
    steps.settle(t)
    expect(quits):eq(0)
    steps.says(t, "pre-commit: 2 tests fail")
    steps.saysNot(t, "Quitting")
    fake:mend()
    steps.press(t, "Enter") -- again, and the app goes on
    expect(app.state.box):eq("")
    expect(quits):eq(0)
end)

test("the app stays when what was asked for ends in conflicts, which are said", function(t)
    steps.start(t, 100, 30)
    fake:setFiles({ { path = "a.txt", oldPath = "", unstaged = "modified" } }, {})
    fake:makeStashesClash()
    steps.press(t, "F3", "F5", "Z")
    steps.press(t, "Enter")
    steps.press(t, "Shift+Z")
    fake:hold("unstash")
    t:press("Space")
    t:waitUntil(function() return work.doing() == "Bringing back the stash" end, 5000, "it has begun")
    t:press("Ctrl+Q")
    t:frames(2)
    expect(quits):eq(0)
    fake:release()
    steps.settle(t)
    expect(quits):eq(0)
    steps.says(t, "The stash came back with conflicts")
    steps.saysNot(t, "Quitting")
end)

test("a fetch isn't waited for, whether it has begun or not", function(t)
    steps.start(t)
    fake:hold("fetch")
    t:press("F")
    t:frames(2)
    t:press("Ctrl+Q")
    t:frames(2)
    expect(quits):eq(1)
    steps.press(t, "Escape")
    fake:release()

    quits = 0
    steps.press(t, "F3", "Down")
    fake:hold("unstage")
    t:press("Space", "F", "Ctrl+Q")
    t:frames(2)
    expect(quits):eq(0)
    fake:calls()
    fake:release()
    steps.settle(t)
    expect(quits):eq(1)
    expect(steps.calls():find("fetch", 1, true)):eq(nil)
end)
