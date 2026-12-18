-- Merging a branch and rebasing onto one, and a rebase that waits.
local app = require "lib.app"
local joining = require "lib.joining"
local steps = require "steps"
local s = app.state

-- The calls that changed something since the last time.
local function made() return steps.calls("mergeIn", "rebaseOnto", "continueRebase", "abortRebase", "makeCommit") end

-- On feature/search in the branches, with no changes.
local function open(t, columns, rows)
    steps.start(t, columns or 110, rows or 30)
    fake:setFiles({}, {})
    steps.press(t, "F5")
    steps.press(t, "F4")
    steps.press(t, "Down")
    made()
end

local function rebaseWithConflicts(t)
    open(t)
    fake:setPull { result = "diverged", ahead = 2, behind = 3, files = { "src/merge/both.cppm" }, usual = "merge" }
    steps.press(t, "B")
    steps.press(t, "Enter")
    expect(made()):eq("rebaseOnto feature/search")
end

test("m merges the selected branch after a question, with one Enter", function(t)
    open(t)
    steps.says(t, "m merge  b rebase onto")
    steps.press(t, "M")
    steps.says(t, "Merge into main?")
    steps.says(t, "3 commits of feature/search. They come into main with a merge commit.")
    steps.press(t, "Escape")
    expect(made()):eq("")
    steps.press(t, "M")
    steps.press(t, "Enter")
    expect(made()):eq("mergeIn feature/search")
    steps.says(t, "Merged feature/search into main")
    expect(s.view):eq("branches")
end)

test("not the branch itself, nor one that has nothing new", function(t)
    open(t)
    fake:setDistance { ours = 2, theirs = 0, pushed = 0 }
    steps.press(t, "M")
    steps.says(t, "main has all of feature/search already")
    expect(s.box):eq("")
    steps.press(t, "Up")
    steps.saysNot(t, "m merge")
    steps.press(t, "M", "B")
    expect(s.box):eq("")
end)

test("a branch that just moves forward is said to", function(t)
    open(t)
    fake:setDistance { ours = 0, theirs = 1, pushed = 0 }
    steps.press(t, "M")
    steps.says(t, "1 commit of feature/search. main has none of its own")
    steps.press(t, "Escape")
    steps.press(t, "B")
    steps.says(t, "it just moves forward by 1 commit of")
end)

test("b rebases, and Enter alone doesn't when commits are pushed already", function(t)
    open(t)
    steps.press(t, "B")
    steps.says(t, "Rebase main?")
    steps.says(t, "2 commits of main are made again, on top of feature/search.")
    steps.saysNot(t, "pushed already")
    steps.press(t, "Enter")
    expect(made()):eq("rebaseOnto feature/search")
    steps.says(t, "Rebased main onto feature/search")
    fake:setDistance { ours = 2, theirs = 3, pushed = 1 }
    steps.press(t, "B")
    steps.says(t, "1 of them is pushed already.")
    steps.press(t, "Enter")
    expect(made()):eq("")
    fake:setDistance { ours = 2, theirs = 3, pushed = 2 }
    steps.press(t, "B")
    steps.says(t, "They are pushed already.")
end)

test("a merge's conflicts are shown in Changes", function(t)
    open(t)
    fake:setPull { result = "diverged", ahead = 2, behind = 3, files = { "src/merge/both.cppm" }, usual = "merge" }
    steps.press(t, "M")
    steps.press(t, "Enter")
    steps.says(t, "Changes, in a merge")
    expect(steps.current(t)):contains("both.cppm")
    steps.press(t, "F4")
    steps.press(t, "Down", "B")
    steps.says(t, "Finish the merge first")
end)

test("conflicts that git resolved as before wait to be looked at", function(t)
    open(t, 140, 30)
    fake:setPull { result = "diverged", ahead = 2, behind = 3, files = {}, usual = "merge", resolved = true }
    steps.press(t, "M")
    steps.press(t, "Enter")
    steps.says(t, "Changes, in a merge")
    steps.says(t, "The merge had conflicts, and git resolved them as you did before.")
    steps.saysNot(t, "Conflicts")
    expect(steps.section "Staged"):eq("src/merge/both.cppm")
    steps.press(t, "X", "Tab", "Enter") -- abort it
    steps.press(t, "F4")
    steps.press(t, "B")
    steps.press(t, "Enter")
    steps.says(t, "Changes, in a rebase")
    steps.says(t, "The rebase had conflicts, and git resolved them as you did before.")
end)

test("git is told what was checked out when the question was asked", function(t)
    for _, key in ipairs { "M", "B" } do
        open(t)
        steps.press(t, key)
        fake:addCommits(1) -- elsewhere, while it is open
        steps.press(t, "Enter")
        steps.says(t, "asked about main at ")
        steps.press(t, "Escape")
    end
end)

test("a rebase stops at conflicts, and c goes on once they are resolved", function(t)
    rebaseWithConflicts(t)
    steps.says(t, "Changes, in a rebase: commit 1 of 2")
    steps.says(t, "The rebase has conflicts in 1 file.")
    expect(steps.line(t, 1)):contains("rebasing main")
    steps.says(t, "x abort rebase")
    steps.saysNot(t, "c continue")
    steps.press(t, "C")
    steps.says(t, "A conflict is left")
    expect(made()):eq("")

    fake:removeMarkers()
    steps.press(t, "Space")
    steps.says(t, "c continue rebase")
    steps.press(t, "Z")
    steps.says(t, "Finish the rebase first")
    steps.press(t, "Shift+A")
    expect(s.box):eq("")
    steps.press(t, "C")
    expect(made()):eq("continueRebase")
    steps.says(t, "commit 2 of 2")
    fake:removeMarkers()
    steps.press(t, "Space")
    steps.press(t, "C")
    steps.says(t, "The rebase is done")
    steps.saysNot(t, "in a rebase")
    steps.saysNot(t, "x abort")
end)

test("X leaves a commit out and x ends the rebase, if that is meant", function(t)
    rebaseWithConflicts(t)
    steps.says(t, "X skip commit")
    steps.press(t, "Shift+X")
    steps.says(t, "Leave this commit out?")
    steps.press(t, "Enter") -- Cancel
    expect(made()):eq("")
    steps.press(t, "Shift+X")
    steps.press(t, "Tab", "Enter")
    expect(made()):eq("continueRebase skip")
    steps.says(t, "commit 2 of 2")
    steps.press(t, "X")
    steps.says(t, "Abort the rebase?")
    steps.press(t, "Tab", "Enter")
    expect(made()):eq("abortRebase")
    steps.says(t, "The rebase was aborted")
    steps.saysNot(t, "in a rebase")
end)

test("git's words show when it didn't work, and small screens have room for all of it", function(t)
    open(t, 60, 16)
    fake:fail("rebaseOnto", "A rebase needs these to be committed or stashed first:\n  a.txt")
    fake:setDistance { ours = 2, theirs = 3, pushed = 2 }
    steps.press(t, "B")
    steps.says(t, "P offers.")
    steps.says(t, "Cancel     Rebase")
    steps.press(t, "Tab", "Enter")
    steps.says(t, "Git couldn't rebase main")
    steps.says(t, "a.txt")
end)

test("while the branch is switched nothing that is about it starts", function(t)
    open(t)
    fake:hold("switchTo")
    t:press("S")
    t:frames(2)
    t:press("Down")
    for _, key in ipairs { "M", "B", "P", "Shift+P", "S" } do
        t:press(key)
        t:frames(10)
        expect(s.box, key):eq("")
        steps.says(t, "Switching: wait for it")
        expect(steps.calls(), key):eq(key == "M" and "switchTo branch feature/search" or "")
    end
    fake:release()
    steps.settle(t)
    steps.press(t, "B")
    steps.says(t, "Rebase feature/search?")
end)

test("c pressed twice goes on once, and X waits until the rebase has stopped", function(t)
    rebaseWithConflicts(t)
    fake:removeMarkers()
    steps.press(t, "Space")
    fake:hold("continueRebase")
    t:press("C", "C", "Shift+X")
    t:frames(3)
    steps.says(t, "Rebasing: wait for it")
    expect(s.box):eq("")
    fake:release()
    steps.settle(t)
    expect(made()):eq("continueRebase")
    steps.press(t, "Shift+X")
    steps.says(t, "without commit 2 of 2")
end)

test("the conflicts are selected, whatever was selected in Changes before", function(t)
    open(t)
    local other = { path = "z.txt", oldPath = "", unstaged = "modified" }
    fake:setFiles({ other }, {})
    steps.press(t, "F3")
    expect(steps.current(t)):contains("z.txt")
    steps.press(t, "F4")
    fake:setFiles({ other, { path = "both.txt", oldPath = "", unstaged = "conflicted" } }, {}) -- as a merge leaves them
    joining.showConflicts { result = "conflicts", files = { "both.txt" } }
    steps.settle(t)
    expect(steps.current(t, "changes_files")):contains("both.txt")
    steps.press(t, "Down", "F5") -- only the first time
    expect(steps.current(t, "changes_files")):contains("z.txt")
end)
