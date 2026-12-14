-- Fetching, pulling and pushing.
local app = require "lib.app"
local steps = require "steps"

-- What was asked of git that isn't only reading.
local function asked()
    local out = {}
    for _, call in ipairs(fake:calls()) do
        for _, name in ipairs { "fetch", "integrate", "push ", "abort", "stage", "makeCommit", "switch", "create" } do
            if call:sub(1, #name) == name then out[#out + 1] = call end
        end
    end
    return table.concat(out, "; ")
end

local function begin(t, columns, rows)
    steps.start(t, columns, rows)
    asked()
end

test("F fetches, says how far it is, and leaves the rest usable", function(t)
    begin(t)
    steps.says(t, "f fetch")
    fake:hold("fetch")
    t:press("F")
    t:frames(3)
    expect(steps.line(t, -1)):contains("Fetching: Receiving objects: 42%  Esc stop")
    t:press("F3")
    t:frames(10)
    steps.says(t, "Staged 3")
    steps.saysNot(t, "Space stage")
    steps.saysNot(t, "n new")
    steps.saysNot(t, "Space stage")
    steps.saysNot(t, "n new")
    t:press("Space", "P", "C")
    t:frames(3)
    steps.says(t, "Fetching: wait for it, or stop it with Esc")
    expect(app.state.box):eq("")
    fake:release()
    steps.settle(t)
    steps.says(t, "Fetched")
    expect(asked()):eq("fetch all")
    steps.saysNot(t, "42%")
end)

test("Escape stops a fetch and a push", function(t)
    begin(t)
    fake:hold("fetch")
    t:press("F")
    t:frames(3)
    steps.press(t, "Escape")
    steps.says(t, "Fetching was stopped")
    steps.saysNot(t, "42%")
    fake:hold("push ")
    steps.press(t, "Shift+P")
    t:press("Enter")
    t:frames(3)
    steps.says(t, "Pushing: Writing objects: 7%")
    steps.press(t, "Escape")
    steps.says(t, "Pushing was stopped")
    steps.says(t, "↑2 ↓1")
    fake:release()
    steps.press(t, "F")
    steps.says(t, "Fetched")
end)

test("P brings the upstream's commits in", function(t)
    begin(t)
    steps.press(t, "P")
    expect(asked()):eq("fetch; integrate ask")
    steps.says(t, "1 commit from origin/main")
    steps.saysNot(t, "↓1")
    fake:setPull { result = "upToDate", ahead = 2, behind = 0, files = {}, usual = "ask" }
    steps.press(t, "P")
    steps.says(t, "Nothing new on origin/main")
    fake:hold("fetch")
    t:press("P")
    t:frames(3)
    steps.press(t, "Escape")
    steps.says(t, "Pulling was stopped")
    expect(asked()):eq("fetch; integrate ask; fetch")
    fake:release()
end)

test("what went apart is merged or rebased, as asked, the usual way first", function(t)
    local function diverge(usual, files)
        fake:setPull { result = "diverged", ahead = 2, behind = 3, files = files or {}, usual = usual }
        steps.press(t, "P")
        steps.says(t, "Merge or rebase?")
        steps.says(t, "main and origin/main went apart: 2 commits here, 3 there.")
        asked()
    end
    begin(t)
    diverge "ask"
    steps.press(t, "Escape")
    steps.saysNot(t, "Merge or rebase?")
    expect(asked()):eq("")
    diverge "merge"
    steps.press(t, "Enter")
    expect(asked()):eq("integrate merge")
    steps.says(t, "Merged 3 commits from origin/main")
    diverge "rebase"
    steps.press(t, "Enter")
    expect(asked()):eq("integrate rebase")
    steps.says(t, "Rebased onto origin/main")
    diverge("rebase", { "src/both.cppm" })
    steps.press(t, "Enter")
    steps.says(t, "The rebase has conflicts in 1 file.")
    steps.says(t, "Changes, in a rebase: commit 1 of 2")
    expect(app.state.view):eq("changes")
end)

test("a merge's conflicts show in Changes, and can be resolved and committed", function(t)
    begin(t)
    fake:setPull { result = "diverged", ahead = 2, behind = 3, files = { "src/merge/both.cppm" }, usual = "merge" }
    steps.press(t, "P")
    steps.press(t, "Enter")
    steps.says(t, "Changes, in a merge")
    steps.says(t, "The merge has conflicts in 1 file.")
    expect(steps.current(t)):contains("both.cppm")
    steps.says(t, "x abort merge")
    steps.press(t, "P")
    steps.says(t, "Finish the merge first: commit it or abort it")
    asked()
    fake:removeMarkers()
    steps.press(t, "Space", "C")
    steps.press(t, "Enter")
    expect(asked()):contains("makeCommit Merge branch 'topic'")
    steps.saysNot(t, "in a merge")
end)

test("a merge is aborted only if that is meant", function(t)
    begin(t)
    fake:startMerge()
    steps.press(t, "X") -- only in Changes
    expect(app.state.box):eq("")
    steps.press(t, "F3", "X")
    steps.says(t, "is lost. Your commits stay.")
    steps.press(t, "Enter") -- Cancel
    steps.says(t, "in a merge")
    expect(asked()):eq("")
    steps.press(t, "X", "Tab", "Enter")
    expect(asked()):eq("abortMerge")
    steps.says(t, "The merge was aborted")
    steps.saysNot(t, "in a merge")
    steps.saysNot(t, "x abort")
end)

test("Shift+P says what goes where, and one Enter pushes it", function(t)
    begin(t)
    steps.press(t, "Shift+P")
    steps.says(t, "2 commits to origin/main")
    steps.press(t, "Escape")
    expect(asked()):eq("")
    steps.press(t, "Shift+P")
    steps.press(t, "Enter")
    expect(asked()):eq("push main origin/main")
    steps.says(t, "Pushed to origin/main")
    steps.saysNot(t, "↑2")
    steps.press(t, "Shift+P")
    steps.says(t, "origin/main has everything already")
    expect(app.state.box):eq("")
end)

test("what was amended replaces the old version on the remote, if that is meant", function(t)
    for _, size in ipairs { { 100, 30 }, { 60, 16 } } do
        begin(t, table.unpack(size))
        fake:setReplaced(1, 0)
        steps.press(t, "Shift+P")
        steps.says(t, "Replace origin/main?")
        steps.says(t, " up, and 1 on the remote is ")
        steps.saysNot(t, "somebody else")
        steps.says(t, "Cancel     Force push")
        steps.press(t, "Enter") -- Cancel
        expect(app.state.box):eq("")
        expect(asked()):eq("")
    end
    begin(t)
    steps.press(t, "Shift+P")
    steps.says(t, "2 commits go up, and 1 on the remote is replaced.")
    steps.says(t, "That is the old version, from before an amend or a rebase.")
    steps.press(t, "Tab", "Enter")
    expect(asked()):eq("push main origin/main over 2")
    steps.says(t, "Pushed to origin/main")

    fake:addCommits(1)
    fake:setReplaced(3, 0)
    steps.press(t, "Shift+P")
    steps.says(t, "1 commit goes up, and 3 on the remote are replaced.")
    steps.says(t, "Those are the old versions, from before an amend or a rebase.")
    steps.press(t, "Tab", "Enter")
    expect(asked()):eq("push main origin/main over 2")
    fake:setReplaced(1, 0) -- the last commit was taken back
    steps.press(t, "Shift+P")
    steps.says(t, "No new commits go up, and 1 on the remote is deleted.")
    steps.says(t, "It was in this branch before.")
end)

test("a force push over somebody else's commits says so", function(t)
    for _, size in ipairs { { 100, 30 }, { 80, 24 }, { 60, 16 } } do
        begin(t, table.unpack(size))
        fake:setReplaced(3, 3)
        steps.press(t, "Shift+P")
        steps.says(t, "They were never in this branch,")
        steps.says(t, "p pulls") -- the rest may be on the next line
        steps.says(t, "instead.")
        steps.says(t, "Cancel     Force push")
        steps.press(t, "Enter") -- Cancel
        expect(app.state.box):eq("")
        expect(asked()):eq("")
    end
    fake:setReplaced(3, 1)
    steps.press(t, "Shift+P")
    steps.says(t, "1 of them was never in this branch,")
    fake:fail("push ", "origin/main has changed on the remote since it was last fetched, so nothing was pushed.")
    steps.press(t, "Tab", "Enter")
    expect(asked()):eq("push main origin/main over 2")
    steps.says(t, "Git couldn't push")
    steps.says(t, "has changed on the remote")
    steps.press(t, "Escape")
    fake:mend()

    fake:setReplaced(0, 0)
    steps.press(t, "Shift+P")
    steps.press(t, "Enter")
    expect(asked()):eq("push main origin/main")
    fake:setReplaced(3, 3) -- only behind
    steps.press(t, "Shift+P")
    steps.says(t, "origin/main has everything already, and 3 commits")
    expect(app.state.box):eq("")
end)

test("a branch without an upstream is published", function(t)
    begin(t)
    fake:setRemotes({ "origin" }, false)
    steps.press(t, "F5", "P")
    steps.says(t, "main has no upstream to pull from: Shift+P publishes it")
    steps.press(t, "Shift+P")
    steps.says(t, "Publish main")
    steps.says(t, "2 commits to origin/main")
    steps.press(t, "Enter")
    expect(asked()):eq("push main origin/main publish")

    fake:setRemotes({ "mine", "origin" }, false)
    for _, size in ipairs { { 80, 24 }, { 60, 16 } } do
        steps.start(t, table.unpack(size))
        steps.press(t, "F5", "Shift+P")
        steps.says(t, "same name to:")
        steps.says(t, "mine")
        steps.says(t, "Cancel     Publish")
        if size[1] == 80 then steps.press(t, "Escape") end
    end
    t:click { type = "RadioButton", text = "origin" }
    steps.settle(t)
    t:click { type = "Button", text = "Publish" }
    steps.settle(t)
    expect(asked()):eq("push main origin/main publish")

    fake:setRemotes({ "mine", "origin" }, false)
    steps.press(t, "F5", "Shift+P")
    steps.press(t, "Shift+Tab", "Shift+Tab", "Space", "Tab", "Tab", "Enter")
    expect(asked()):eq("push main origin/main publish")
end)

test("no remote: the keys aren't offered, and say why", function(t)
    begin(t)
    fake:setRemotes({}, false)
    steps.press(t, "F5")
    steps.saysNot(t, "f fetch")
    steps.saysNot(t, "Shift+P")
    for _, key in ipairs { "F", "P", "Shift+P" } do
        steps.press(t, key)
        steps.says(t, "There is no remote")
    end
    expect(asked()):eq("")
end)

test("git's words show when it didn't work", function(t)
    for _, size in ipairs { { 100, 30 }, { 60, 16 } } do
        begin(t, table.unpack(size))
        fake:fail("push ", "Pull first: origin/main has commits you don't have.")
        steps.press(t, "Shift+P")
        steps.press(t, "Enter")
        steps.says(t, "Git couldn't push")
        steps.says(t, "Pull first")
        steps.press(t, "Escape")
        fake:fail("integrate", "Your changes to these files are in the way:\n" .. ("  a file\n"):rep(30) .. "  the last file")
        steps.press(t, "P")
        steps.says(t, "are in the way")
        steps.saysNot(t, "the last file")
        for _ = 1, 20 do t:press("PageDown") end
        t:frames(2)
        steps.says(t, "the last file")
        steps.press(t, "Escape")
        fake:mend()
    end
    steps.press(t, "P")
    steps.says(t, "1 commit from origin/main")
end)

test("by mouse, light and small", function(t)
    begin(t, 60, 16)
    steps.press(t, "F6")
    t:click { textContains = " push " }
    steps.settle(t)
    t:click { type = "Button", text = "Cancel" }
    steps.settle(t)
    expect(asked()):eq("")
    t:click { textContains = " push " }
    steps.settle(t)
    t:click { type = "Button", text = "Push" }
    steps.settle(t)
    expect(asked()):eq("push main origin/main")
    fake:hold("fetch")
    t:press("F")
    t:frames(3)
    t:click { textContains = " stop " }
    steps.settle(t)
    steps.says(t, "Fetching was stopped")
    fake:release()
    steps.press(t, "F6")
end)
