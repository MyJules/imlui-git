-- Going through the parts of the views with the keys and the mouse.
local commits = require "lib.commits"
local steps = require "steps"
local s = steps.state

test("Enter goes from the commits to the files to the diff, Escape back a step at a time", function(t)
    steps.start(t)
    steps.says(t, "Commits")
    steps.press(t, "Enter")
    expect(s.commits):eq("commit")
    steps.says(t, "Ada Lovelace <ada@example.com>")
    expect(steps.current(t)):contains("docs/getting-started.md")
    steps.press(t, "DownArrow", "Enter")
    expect(s.commits):eq("diff")
    steps.says(t, "src/app/window.cppm")
    steps.says(t, "void show(Size size); // of src/app/window.cppm")
    steps.press(t, "Enter") -- nothing deeper
    expect(s.commits):eq("diff")
    steps.press(t, "Escape")
    expect(steps.current(t)):contains("src/app/window.cppm")
    steps.press(t, "Escape")
    expect(s.commits):eq("list")
    steps.press(t, "Escape") -- nor further back
    expect(s.commits):eq("list")
    expect(s.view):eq("commits")
end)

test("Tab goes round the parts, Shift+Tab the other way", function(t)
    steps.start(t)
    for _, part in ipairs { "commit", "diff", "list" } do
        steps.press(t, "Tab")
        expect(s.commits):eq(part)
    end
    for _, part in ipairs { "diff", "commit", "list" } do
        steps.press(t, "Shift+Tab")
        expect(s.commits):eq(part)
    end
end)

test("Shift+Tab goes to the last part also before the commit was read", function(t)
    steps.start(t)
    steps.press(t, "Shift+Tab")
    expect(s.commits):eq("diff")
    steps.settle(t) -- the commit, then its diff
    steps.says(t, "// of docs/getting-started.md")
end)

test("a commit without files has no diff", function(t)
    steps.start(t, 130, 24)
    steps.press(t, "DownArrow", "DownArrow", "DownArrow", "Enter")
    steps.says(t, "No files changed")
    steps.says(t, "No file selected")
end)

test("F2, F3 and F4 show the views, each one where it was left", function(t)
    steps.start(t)
    steps.press(t, "DownArrow", "Enter", "F3")
    steps.says(t, "Conflicts 1")
    steps.press(t, "F4")
    steps.says(t, "Remote branches 2")
    steps.press(t, "F2")
    steps.says(t, "Zoë Müller <zoe@example.com>")
end)

test("the arrows, Page Up and Down, Home and End move and stop at the ends", function(t)
    steps.start(t)
    steps.press(t, "UpArrow")
    expect(steps.current(t)):contains("[main]")
    steps.press(t, "DownArrow", "J", "K", "DownArrow")
    expect(steps.current(t)):contains("{origin/main}")
    steps.press(t, "PageDown")
    expect(steps.current(t)):contains("83a12e3") -- 18 further: the list has 19 lines
    steps.press(t, "PageUp", "PageUp")
    expect(steps.current(t)):contains("[main]")
    steps.press(t, "End")
    expect(commits.cursor.index):eq(200)
    steps.press(t, "Home")
    expect(steps.current(t)):contains("[main]")
end)

test("in the message, Enter goes to the files", function(t)
    steps.start(t)
    steps.press(t, "Enter")
    steps.press(t, "Home")
    expect(steps.current(t)):contains("修复")
    steps.says(t, "Enter files")
    steps.press(t, "Enter")
    expect(steps.current(t)):contains("docs/getting-started.md")
end)

test("a long message shows its start beside the list, and its files once it has the keys", function(t)
    steps.start(t, 120, 24)
    steps.press(t, "DownArrow", "DownArrow", "DownArrow", "DownArrow")
    steps.says(t, "Paragraph 1 of a long story.")
    steps.saysNot(t, "2 files")
    steps.press(t, "Enter")
    expect(steps.current(t)):contains("src/app/window.cppm")
    steps.press(t, "Home")
    steps.says(t, "Paragraph 1 of a long story.")
end)

test("a click goes to a line, another one opens it", function(t)
    steps.start(t)
    t:click { text = "Remove what nobody calls", index = 1 }
    steps.settle(t)
    expect(s.commits):eq("list")
    expect(steps.current(t)):contains("Remove what nobody calls")
    steps.press(t, "DownArrow") -- the keys go on from there
    expect(steps.current(t)):contains("fec517a")
    t:click { text = "Remove what nobody calls", index = 1 }
    t:click { text = "Remove what nobody calls", index = 1 }
    steps.settle(t)
    expect(s.commits):eq("commit")
    steps.says(t, "Zoë Müller <zoe@example.com>")
    t:click { text = "Branches" }
    steps.settle(t)
    steps.says(t, "Remote branches 2")
end)

test("on a wide screen a click in the details gives them the keys", function(t)
    steps.start(t, 130, 30)
    t:click { text = "src/app/window.cppm", index = 1 }
    steps.settle(t)
    expect(s.commits):eq("commit")
    steps.says(t, "// of src/app/window.cppm")
    t:click "commits_diff"
    steps.settle(t)
    expect(s.commits):eq("diff")
end)

test("the wheel scrolls without moving the current line", function(t)
    steps.start(t)
    t:scroll("commits_list", 5)
    t:frames(10)
    expect(steps.current(t)):eq("")
    steps.press(t, "DownArrow")
    expect(steps.current(t)):contains("d880cd6")
end)
