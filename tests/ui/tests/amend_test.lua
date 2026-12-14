-- Amending the last commit, in the box a commit is written in.
local app = require "lib.app"
local commits = require "lib.commits"
local steps = require "steps"
local writing = require "lib.writing"

local SUMMARY = "修复在窄终端中换行的错误" -- the last commit's
local BODY = "It was asked for on every frame, which a slow disk made visible.\n\n- The watcher tells when it changed.\n"
    .. "- Für große Ordner wichtig."

local function open(t, columns, rows)
    steps.start(t, columns, rows)
    fake:removeMarkers()
    steps.press(t, "F3", "Space") -- the conflict's file, resolved
end

-- What was committed or amended since the last time.
local function made()
    local out = {}
    for _, call in ipairs(fake:calls()) do
        if call:find("^makeCommit ") or call:find("^amend ") then out[#out + 1] = call end
    end
    return table.concat(out, "; ")
end

test("A has the last commit's message, and Enter puts what is staged into it", function(t)
    open(t, 140, 30)
    steps.says(t, "A amend")
    steps.press(t, "Shift+A")
    steps.says(t, "Amend the last commit")
    steps.says(t, "Commit 0f99051 on main, with 4 staged files added.")
    steps.says(t, "Enter amend (Summary)")
    steps.saysNot(t, "already has it")
    expect(writing.summary):eq(SUMMARY)
    expect(writing.description):eq(BODY)
    t:type("Wrap as it should") -- it is selected
    steps.press(t, "Enter")
    expect(made()):eq("amend 0 Wrap as it should\n\n" .. BODY .. "\n")
    expect(app.state.box):eq("")
    steps.says(t, "Amended ")
    steps.says(t, ": Wrap as it should")
    steps.saysNot(t, "Staged 4")
    steps.says(t, "↑2 ↓1")
    steps.press(t, "F2")
    expect(steps.current(t)):contains("Wrap as it should")
    expect(commits.rows()[2].shortId):eq("d880cd6") -- the old one is gone
end)

test("the list looks no further for a commit that was replaced", function(t)
    open(t)
    fake:calls()
    steps.press(t, "Shift+A", "Enter", "F2")
    for _, call in ipairs(fake:calls()) do
        if call:find("^log") then expect(call):eq("log  '' 0+200") end
    end
    expect(commits.cursor.index):eq(1)
end)

test("with nothing staged only the message changes, and has to", function(t)
    open(t)
    steps.press(t, "A", "A") -- all, then nothing
    steps.press(t, "Shift+A")
    steps.says(t, "Commit 0f99051 on main: only its message changes.")
    steps.press(t, "Enter")
    steps.says(t, "There is nothing to amend")
    expect(made()):eq("")
    steps.press(t, "End")
    t:type("!")
    steps.press(t, "Enter")
    expect(made()):eq("amend 0 " .. SUMMARY .. "!\n\n" .. BODY .. "\n")
end)

test("a commit that was pushed is said to be, at every size", function(t)
    for _, size in ipairs { { 100, 30 }, { 80, 24 }, { 60, 16 } } do
        open(t, table.unpack(size))
        if size[1] == 100 then steps.press(t, "Shift+P", "Enter") end
        steps.press(t, "Shift+A")
        steps.says(t, "origin/main already has it.")
        steps.says(t, "a force push, which")
        steps.says(t, "offers.") -- maybe on the next line
        steps.says(t, "Cancel     Amend")
        steps.press(t, "Escape")
    end
end)

test("the texts of a new commit and of an amend don't touch each other", function(t)
    open(t)
    steps.press(t, "C")
    t:type("New one")
    steps.press(t, "Tab")
    t:type("its body")
    steps.press(t, "Escape")

    steps.press(t, "Shift+A", "Escape") -- nothing typed
    steps.press(t, "Shift+A")
    expect(writing.summary):eq(SUMMARY)
    t:type("Better")
    steps.press(t, "Escape")

    steps.press(t, "C")
    steps.says(t, "4 files on main")
    expect(writing.summary):eq("New one")
    expect(writing.description):eq("its body")
    steps.press(t, "Escape", "Shift+A")
    expect(writing.summary):eq("Better")
    expect(writing.description):eq(BODY)
    steps.press(t, "Enter")
    expect(made()):eq("amend 0 Better\n\n" .. BODY .. "\n")

    steps.press(t, "A", "C")
    expect(writing.summary):eq("New one")
    steps.press(t, "Enter")
    expect(made()):eq("makeCommit New one\n\nits body\n")
    steps.press(t, "Shift+A")
    expect(writing.summary):eq("New one") -- the last commit's now
end)

test("when the last commit is another one by now, what was typed stays, and the box says so", function(t)
    open(t, 120, 30)
    steps.press(t, "Shift+A", "Escape")
    fake:addCommits(1)
    steps.press(t, "Shift+A")
    expect(writing.summary):eq("New commit 1") -- nothing was typed
    t:type("Better")
    fake:addCommits(1)
    steps.press(t, "Escape", "F5", "Shift+A")
    expect(writing.summary):eq("Better")
    steps.says(t, "This text was written for ")
    steps.says(t, "commit 2.")
    steps.press(t, "Enter")
    expect(made()):contains(" Better\n")
    steps.press(t, "Shift+A")
    steps.saysNot(t, "was written for")
end)

test("an open box says that the last commit is another one by now", function(t)
    open(t, 120, 30)
    fake:watch()
    steps.press(t, "Shift+A")
    fake:addCommits(1)
    t:waitUntil(function() return t:screen():find("The last commit is another one by now", 1, true) end, 8000, "the new commit")
end)

test("what is typed before the last commit is read is no command", function(t)
    open(t)
    fake:calls()
    fake:hold("lastCommit")
    t:press("Shift+A")
    t:frames(2)
    steps.says(t, "Reading the last commit...")
    t:press("A", "Enter")
    t:type("apf")
    fake:release()
    steps.settle(t)
    for _, call in ipairs(fake:calls()) do expect(call:find("^stage") or call:find("^fetch") or call:find("^amend")):eq(nil) end
    expect(writing.summary):eq(SUMMARY)
    steps.press(t, "Escape")
    fake:fail("lastCommit", "no such thing")
    steps.press(t, "Shift+A")
    steps.says(t, "no such thing")
    expect(app.state.box):eq("")
    fake:mend()
    fake:hold("lastCommit")
    t:press("Shift+A", "Escape", "C")
    t:frames(2)
    fake:release()
    steps.settle(t)
    expect(writing.summary):eq("") -- the new commit's
end)

test("a commit that waits behind a change that fails isn't made, and the box says why", function(t)
    open(t)
    steps.press(t, "C")
    t:type("New one")
    steps.press(t, "Escape")
    fake:hold("unstage") -- what Space does with the selected one
    t:press("Space")
    t:frames(2)
    t:press("C")
    t:frames(2)
    fake:fail("unstage", "the index is locked")
    t:press("Enter")
    t:frames(2)
    steps.says(t, "Git is committing...")
    fake:release()
    steps.settle(t)
    fake:mend()
    steps.says(t, "Not done, as what came before it failed: Unstaging")
    expect(writing.summary):eq("New one")
    expect(made()):eq("")
    steps.press(t, "Enter")
    expect(made()):eq("makeCommit New one\n")
end)

test("a merge's prepared message that comes late doesn't get into an amend", function(t)
    open(t)
    fake:hold("preparedMessage")
    t:press("C", "Escape")
    t:frames(2)
    fake:release()
    steps.press(t, "Shift+A")
    expect(writing.summary):eq(SUMMARY)
end)

test("git's message is shown and the text stays", function(t)
    for _, size in ipairs { { 100, 30 }, { 60, 16 } } do
        open(t, table.unpack(size))
        fake:fail("amend", "pre-commit: 2 tests fail")
        steps.press(t, "Shift+A")
        t:type("Better")
        steps.press(t, "Enter")
        steps.says(t, "pre-commit: 2 tests fail")
        steps.says(t, "Better")
        steps.press(t, "Escape", "Shift+A")
        steps.saysNot(t, "pre-commit")
        steps.says(t, "Better")
        steps.press(t, "Escape")
        fake:mend()
    end
    steps.press(t, "Shift+A", "Enter")
    expect(made()):contains("amend 0 Better\n")
end)

test("while one is made the other waits", function(t)
    open(t)
    steps.press(t, "Shift+A")
    fake:hold("amend")
    t:press("Enter")
    t:frames(3)
    steps.says(t, "Git is amending...")
    t:press("Escape")
    t:frames(2)
    steps.says(t, "Amending...")
    t:press("C")
    t:frames(2)
    steps.says(t, "Amending: wait for it")
    expect(app.state.box):eq("")
    t:press("Shift+A")
    t:frames(2)
    steps.says(t, "Git is amending...")
    fake:release()
    steps.settle(t)
    expect(app.state.box):eq("")

    steps.press(t, "A", "C")
    t:type("New one")
    fake:hold("makeCommit")
    t:press("Enter", "Escape")
    t:frames(2)
    t:press("Shift+A")
    t:frames(2)
    steps.says(t, "Committing: wait for it")
    fake:release()
    steps.settle(t)
end)

test("it isn't done in a merge, with conflicts or while a remote is awaited", function(t)
    steps.start(t, 120, 30)
    steps.press(t, "F3")
    steps.saysNot(t, "A amend")
    steps.press(t, "Shift+A")
    steps.says(t, "A conflict is left")
    fake:removeMarkers()
    steps.press(t, "Space")
    fake:hold("fetch")
    t:press("F")
    t:frames(2)
    t:press("Shift+A")
    t:frames(2)
    steps.says(t, "Fetching: wait for it")
    fake:release()
    steps.settle(t)
    fake:startMerge()
    steps.press(t, "F5", "Shift+A")
    steps.says(t, "Finish the merge first")
    expect(app.state.box):eq("")
end)

test("by mouse", function(t)
    open(t, 140, 30)
    t:click { textContains = " amend " }
    steps.settle(t)
    t:type("Clicked")
    t:click { type = "Button", text = "Amend" }
    steps.settle(t)
    expect(made()):contains("amend 0 Clicked\n")
end)
