-- Switching to a branch, and making one.
local app = require "lib.app"
local new_branch = require "lib.new_branch"
local steps = require "steps"

local function asked()
    local last
    for _, call in ipairs(fake:calls()) do
        if call:find("^switchTo") or call:find("^createBranch") then last = call end
    end
    return last
end

test("S switches to the selected branch", function(t)
    steps.start(t, 100, 30)
    steps.press(t, "F4")
    expect(steps.current(t)):contains("* main")
    steps.saysNot(t, "s switch")
    steps.press(t, "S")
    expect(asked()):eq(nil)
    steps.press(t, "Down")
    steps.says(t, "s switch")
    steps.press(t, "S")
    expect(asked()):eq("switchTo branch feature/search")
    steps.says(t, "On feature/search")
    expect(steps.line(t, 1)):contains("feature/search")
end)

test("a remote's branch is switched to as a local one, a tag isn't", function(t)
    steps.start(t)
    steps.press(t, "F4")
    t:click { text = "origin/release" }
    steps.settle(t)
    steps.press(t, "S")
    expect(asked()):eq("switchTo remote origin/release")
    steps.says(t, "On release")
    steps.press(t, "End")
    steps.saysNot(t, "s switch")
    steps.press(t, "S")
    expect(asked()):eq(nil)
end)

test("changes in the way are named", function(t)
    steps.start(t)
    fake:fail("switchTo", "Your changes to these files are in the way:\n  src/a.cpp\n  src/b.cpp")
    steps.press(t, "F4", "Down", "S")
    steps.says(t, "Git couldn't switch to feature/search")
    steps.says(t, "src/b.cpp")
    steps.press(t, "Escape")
    expect(steps.current(t)):contains("feature/search")
end)

test("N makes a branch from the selected branch", function(t)
    steps.start(t)
    steps.press(t, "F4", "Down", "N")
    steps.says(t, "At feature/search")
    t:type("sfn/new") -- keys of the list too
    steps.press(t, "Enter")
    expect(asked()):eq("createBranch sfn/new 5")
    steps.says(t, "On the new branch sfn/new")
    expect(app.state.box):eq("")
    expect(steps.line(t, 1)):contains("sfn/new")
end)

test("N makes a branch from the selected commit, and a name git refuses can be mended", function(t)
    for _, size in ipairs { { 100, 30 }, { 60, 16 } } do
        steps.start(t, table.unpack(size))
        steps.press(t, "F2", "Home", "Down", "N")
        steps.says(t, "d880cd6 Faster start")
        steps.press(t, "Enter")
        steps.says(t, "The name is missing.")
        expect(asked()):eq(nil)
        t:type("two words")
        steps.press(t, "Enter")
        steps.says(t, [["two words" can't be a branch's name]])
        expect(new_branch.name):eq("two words")
        t:type("fine") -- it is selected
        steps.press(t, "Enter")
        expect(asked()):eq("createBranch fine 1")
        expect(app.state.box):eq("")
    end
end)

test("Escape and Cancel make none, also by mouse", function(t)
    steps.start(t, 60, 16)
    steps.press(t, "N")
    t:type("no")
    steps.press(t, "Escape")
    expect(app.state.box):eq("")
    steps.press(t, "N")
    expect(new_branch.name):eq("")
    t:click { type = "Button", text = "Cancel" }
    steps.settle(t)
    steps.press(t, "N")
    t:type("yes")
    t:click { type = "Button", text = "Create" }
    steps.settle(t)
    expect(asked()):eq("createBranch yes 0")
end)

test("the box opened again while a branch is made still has its name", function(t)
    steps.start(t)
    steps.press(t, "N")
    t:type("mine")
    fake:hold("createBranch")
    t:press("Enter", "Escape", "N")
    t:frames(2)
    expect(app.state.box):eq("branch")
    fake:fail("createBranch", "it is there already")
    fake:release()
    steps.settle(t)
    steps.says(t, "it is there already")
    expect(new_branch.name):eq("mine")
    fake:mend()
end)
