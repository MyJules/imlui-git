-- Deleting branches.
local app = require "lib.app"
local steps = require "steps"
local s = app.state

-- The calls that deleted something since the last time.
local function deleted()
    local out = {}
    for _, call in ipairs(fake:calls()) do
        if call:find("^deleteBranch") then out[#out + 1] = call end
    end
    return table.concat(out, "; ")
end

-- On feature/search in the branches.
local function open(t)
    steps.start(t, 110, 30)
    steps.press(t, "F4")
    steps.press(t, "Down")
end

test("d deletes a merged branch after a question, with one Enter", function(t)
    open(t)
    steps.says(t, "d delete")
    steps.press(t, "D")
    steps.says(t, "Delete feature/search?")
    steps.says(t, "Only the branch here is deleted, not one on a remote.")
    steps.says(t, "Its commits stay: another branch or a tag has them all.")
    steps.press(t, "Escape")
    expect(deleted()):eq("")
    steps.press(t, "D")
    steps.press(t, "Enter")
    expect(deleted()):eq("deleteBranch branch feature/search 5")
    steps.says(t, "Deleted feature/search. It was at ")
    expect(steps.current(t)):contains("fix/a-branch") -- the next one
end)

test("Enter alone doesn't delete a branch whose commits would be lost", function(t)
    open(t)
    fake:setUnmerged(3)
    steps.press(t, "D")
    steps.says(t, "3 commits of it are in no other branch or tag, and are lost with it.")
    steps.press(t, "Enter")
    expect(s.box):eq("")
    expect(deleted()):eq("")
    fake:setUnmerged(1)
    steps.press(t, "D")
    steps.says(t, "1 commit of it is in no other branch or tag, and is lost with it.")
    t:click { type = "Button", text = "Delete" }
    steps.settle(t)
    expect(deleted()):eq("deleteBranch branch feature/search 5")
end)

test("a remote's branch is deleted there, never with Enter alone", function(t)
    open(t)
    t:click { text = "origin/release" }
    steps.settle(t)
    steps.press(t, "D")
    steps.says(t, "Delete origin/release on the remote?")
    steps.says(t, "for everybody who uses it")
    steps.press(t, "Enter")
    expect(deleted()):eq("")
    steps.press(t, "D")
    t:click { type = "Button", text = "Delete on the remote" }
    steps.settle(t)
    expect(deleted()):eq("deleteBranch remote origin/release 9")
end)

test("not the branch one is on, nor a tag", function(t)
    open(t)
    steps.press(t, "Up")
    steps.saysNot(t, "d delete")
    steps.press(t, "D")
    steps.says(t, "You are on this branch: switch to another one first")
    steps.press(t, "End")
    steps.saysNot(t, "d delete")
    steps.press(t, "D")
    steps.says(t, "Only branches can be deleted here, not tags")
    expect(s.box):eq("")
    expect(deleted()):eq("")
end)

test("Commits go back to HEAD when their branch is deleted", function(t)
    open(t)
    steps.press(t, "Enter")
    expect(s.ref):eq("feature/search")
    steps.press(t, "F4")
    steps.press(t, "D")
    steps.press(t, "Enter")
    steps.press(t, "F2")
    expect(s.ref):eq("")
    steps.saysNot(t, "Commits of")
end)

test("what git says against it is shown", function(t)
    open(t)
    fake:fail("deleteBranch", "cannot delete branch 'feature/search' used by worktree at 'E:/other'")
    steps.press(t, "D")
    steps.press(t, "Enter")
    steps.says(t, "Git couldn't delete feature/search")
    steps.says(t, "used by worktree")
end)
