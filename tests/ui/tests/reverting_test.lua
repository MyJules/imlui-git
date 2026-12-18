-- Reverting in the list of changes: always asked first.
local app = require "lib.app"
local question = require "lib.question"
local steps = require "steps"

-- What was asked of git that changes something.
local function writes() return steps.calls("revert ", "stage") end

local function open(t, columns, rows)
    steps.start(t, columns, rows)
    steps.press(t, "F3")
    writes()
end

-- What the box says, as one line.
local function asked(t)
    local lines = {}
    for line in t:screen():gmatch("[^\n]+") do
        lines[#lines + 1] = line:match("\u{2502}(.*)\u{2502}") or line:match("\u{250C}\u{2500}(.*)\u{2510}")
    end
    return (table.concat(lines, " "):gsub("%s+", " "))
end

local function expectAsked(t, ...)
    expect(app.state.box):eq("question")
    for _, text in ipairs { ... } do expect(asked(t)):contains(text) end
end

test("Shift+R pressed while the files are read again asks once they are there", function(t)
    open(t)
    fake:hold("status")
    t:press("F5")
    t:frames(2)
    t:press("Shift+R")
    t:frames(3)
    expect(app.state.box):eq("")
    fake:release()
    steps.settle(t)
    expectAsked(t, "Revert all that isn't staged?")
end)

test("Shift+R that waited for the files asks nothing once something else was done", function(t)
    open(t)
    fake:hold("status")
    t:press("F5")
    t:frames(2)
    t:press("Shift+R")
    t:frames(3)
    t:press("A") -- stage all: what Shift+R was about is another thing now
    t:frames(3)
    fake:release()
    steps.settle(t)
    expect(app.state.box):eq("")
end)

test("nor when the files couldn't be read", function(t)
    open(t)
    fake:hold("status")
    t:press("F5")
    t:frames(2)
    t:press("Shift+R")
    t:frames(3)
    fake:fail("status", "the folder is away")
    fake:release()
    steps.settle(t)
    t:wait(300)
    fake:mend()
    steps.press(t, "F5")
    expect(app.state.box):eq("")
end)

test("r asks first, and Enter and Esc change nothing", function(t)
    open(t)
    steps.toFile(t, "Not staged", "docs/notes.md")
    for _, key in ipairs { "Enter", "Escape" } do
        steps.press(t, "R")
        expectAsked(t, "Revert the file?", "docs/notes.md", "It goes back to the last commit and loses its changes.",
            "This can't be undone.")
        steps.press(t, key)
        expect(app.state.box):eq("")
    end
    steps.press(t, "Shift+R", "Enter")
    steps.press(t, "Shift+R", "Escape")
    expect(app.state.box):eq("")
    expect(writes()):eq("")
    expect(steps.current(t)):contains("docs/notes.md")
end)

test("a file that isn't staged goes back, and the next one is selected", function(t)
    open(t)
    steps.toFile(t, "Not staged")
    steps.press(t, "R")
    expectAsked(t, "src/app/window.cppm", "It loses the changes that aren't staged. What is staged of it stays.")
    steps.press(t, "Tab", "Enter")
    expect(writes()):eq("revert not staged: back src/app/window.cppm; gone ")
    expect(steps.section "Staged"):contains("src/app/window.cppm")
    expect(steps.section "Not staged"):eq("src/search/finder.cppm docs/notes.md tests/old_test.cpp")
    expect(steps.current(t)):contains("M src/search/finder.cppm")

    steps.toFile(t, "Not staged", "tests/old_test.cpp")
    steps.press(t, "R")
    expectAsked(t, "It comes back as it was committed.")
    expect(asked(t):find("undone", 1, true)):eq(nil) -- nothing is lost
    steps.press(t, "Tab", "Enter")
    expect(steps.current(t)):contains("docs/notes.md")
end)

test("an untracked file or folder is deleted, and the question says so", function(t)
    open(t)
    steps.toFile(t, "Untracked", "zażółć gęślą.txt")
    steps.says(t, "r delete")
    steps.press(t, "R")
    expectAsked(t, "Delete the file?", "zażółć gęślą.txt", "It is deleted: git has no copy of it.")
    steps.press(t, "Tab", "Enter")
    expect(writes()):eq("revert not staged: back ; gone zażółć gęślą.txt")
    expect(steps.current(t)):contains("scratch.txt")

    fake:setFiles({ { path = "new/", unstaged = "untracked" } }, {})
    steps.press(t, "F5", "R")
    expectAsked(t, "Delete the folder?", "new/", "2 files in it are deleted: git has no copy of them.",
        "Ignored files stay.")
    steps.press(t, "Tab", "Enter")
    expect(writes()):eq("revert not staged: back ; gone new/one, new/two")
    steps.says(t, "Nothing to commit")
end)

test("a staged file goes back to the last commit, with what isn't staged of it", function(t)
    open(t)
    steps.toFile(t, "Staged")
    steps.press(t, "R")
    expectAsked(t, "It goes back to the last commit: what is staged of it is lost, and what isn't staged too.")
    steps.press(t, "Tab", "Enter")
    expect(writes()):eq("revert staged: back src/app/window.cppm; gone ")
    expect(steps.section "Not staged"):eq("src/search/finder.cppm docs/notes.md tests/old_test.cpp")

    expect(steps.current(t)):contains("A src/new_page.cppm")
    steps.press(t, "R")
    expectAsked(t, "Delete the file?", "It isn't in the last commit, so it is deleted.")
    steps.press(t, "Tab", "Enter")
    expect(writes()):eq("revert staged: back ; gone src/new_page.cppm")

    steps.press(t, "R")
    expectAsked(t, "Revert the file?", "src/find.cppm → src/search/finder.cppm",
        "The new file isn't in the last commit, so it is deleted, with what isn't staged. "
            .. "The old one comes back as it was committed.")
    steps.press(t, "Tab", "Enter")
    expect(writes()):eq("revert staged: back src/find.cppm; gone src/search/finder.cppm")
    expect(steps.section "Staged"):eq("")
end)

test("a file in conflict is refused, and R leaves it alone", function(t)
    open(t)
    steps.saysNot(t, "r revert")
    steps.press(t, "R")
    expect(app.state.box):eq("")
    steps.says(t, "src/merge/both.cppm is in conflict: resolve it in an editor")
    fake:startMerge()
    steps.press(t, "F5", "R")
    steps.says(t, "both.cppm is in conflict: resolve it, or abort the merge with")
    fake:setFiles({ { path = "src/merge/both.cppm", unstaged = "conflicted" } }, {})
    steps.press(t, "F5", "Shift+R")
    expect(app.state.box):eq("")
    steps.says(t, "Left alone: src/merge/both.cppm (in conflict).")
    expect(writes()):eq("")
end)

test("Shift+R reverts all that isn't staged, then all that is", function(t)
    open(t, 100, 30)
    steps.says(t, "R revert all")
    steps.press(t, "Shift+R")
    expectAsked(t, "Revert all that isn't staged?",
        "3 files lose their changes that aren't staged. 1 deleted file comes back.",
        "2 untracked files are deleted", "What is staged stays.", "Left alone: src/merge/both.cppm (in conflict).")
    steps.press(t, "Tab", "Enter")
    expect(writes()):eq("revert not staged: back src/app/window.cppm, src/search/finder.cppm, docs/notes.md, "
        .. "tests/old_test.cpp; gone scratch.txt, zażółć gęślą.txt")
    expect(steps.section "Not staged" .. steps.section "Untracked"):eq("")
    expect(steps.section "Staged"):eq("src/app/window.cppm src/new_page.cppm src/search/finder.cppm")

    steps.press(t, "Shift+R")
    expectAsked(t, "Revert all that is staged?", "3 files go back to the last commit",
        "1 of them isn't in it and is deleted.")
    steps.press(t, "Tab", "Enter")
    expect(writes()):eq("revert staged: back src/app/window.cppm, src/find.cppm; gone src/new_page.cppm, "
        .. "src/search/finder.cppm")
    expect(steps.section "Staged"):eq("")
    expect(steps.section "Conflicts"):eq("src/merge/both.cppm")
end)

test("submodules and other repositories are left alone", function(t)
    open(t, 100, 30)
    fake:setFiles({ { path = "library", unstaged = "modified" }, { path = "a.txt", staged = "modified" } },
        { "library" })
    steps.press(t, "F5")
    steps.toFile(t, "Not staged")
    steps.press(t, "R")
    expect(app.state.box):eq("")
    steps.says(t, "Left alone: library (a submodule).")
    steps.press(t, "Shift+R") -- there is nothing else that isn't staged
    expectAsked(t, "1 file goes back to the last commit", "Left alone: library (a submodule).")
    steps.press(t, "Tab", "Enter")
    expect(writes()):eq("revert staged: back a.txt; gone ")
    steps.press(t, "Shift+R")
    steps.says(t, "Nothing to revert. Left alone: library (a submodule).")
end)

test("what git says is shown", function(t)
    open(t)
    steps.toFile(t, "Not staged", "docs/notes.md")
    fake:fail("revert ", "failed to write\nthe disk is full")
    steps.press(t, "R")
    steps.press(t, "Tab", "Enter")
    steps.says(t, "Git couldn't revert all of docs/notes.md")
    steps.says(t, "the disk is full")
    steps.press(t, "Escape")
    fake:mend()
    expect(steps.section "Not staged"):contains("docs/notes.md")
end)

test("in 60 columns the questions and the keys show whole", function(t)
    open(t, 60, 16)
    local function fits(...)
        expectAsked(t, ...)
        steps.says(t, "\u{250C}\u{2500}") -- the box's corners
        steps.says(t, "\u{2518}")
        steps.says(t, "Cancel")
        expect(steps.line(t, 16)):contains("Ctrl+Q quit")
        steps.press(t, "Escape")
        expect(steps.line(t, 16)):contains("Ctrl+Q quit")
    end
    steps.toFile(t, "Staged")
    steps.press(t, "R")
    fits("src/app/window.cppm", "This can't be undone.", "Revert")
    steps.toFile(t, "Staged", "src/search/finder.cppm")
    fake:startMerge()
    steps.press(t, "F5", "R")
    fits("src/find.cppm", "What the merge brought is lost as well.", "This can't be undone.")
    steps.press(t, "Shift+R")
    fits("3 files lose", "2 untracked files are deleted", "This can't be undone.", "Revert all")
end)

test("long paths leave room for what a question warns of, and the rest of a long text scrolls", function(t)
    open(t, 60, 16)
    local folder = ("folder/"):rep(20)
    fake:setFiles({ { path = folder .. "new.txt", oldPath = folder .. "old.txt", staged = "renamed" } }, {})
    steps.press(t, "F5")
    steps.press(t, "R")
    steps.says(t, "folder/old.txt")
    steps.says(t, "This can't be undone.")
    steps.says(t, "Cancel     Revert")
    steps.press(t, "Escape")
    for _ = 1, 2 do -- from its start each time
        question.ask { title = "Sure?", text = ("a line\n"):rep(20) .. "the last one", answers = {} }
        steps.settle(t)
        steps.says(t, "a line")
        steps.saysNot(t, "the last one")
        steps.says(t, "PgUp PgDn show the rest")
        steps.says(t, "Cancel")
        steps.press(t, "PageDown", "PageDown", "PageDown", "PageDown")
        steps.says(t, "the last one")
        steps.press(t, "Escape")
    end
end)
