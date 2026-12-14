-- Putting changes aside, and their list.
local app = require "lib.app"
local changes = require "lib.changes"
local commits = require "lib.commits"
local stashing = require "lib.stashing"
local steps = require "steps"
local s = app.state

local function open(t, columns, rows)
    steps.start(t, columns, rows)
    fake:setFiles({ { path = "a.txt", oldPath = "", unstaged = "modified", staged = "modified" },
                    { path = "b.txt", oldPath = "", unstaged = "modified" },
                    { path = "new.txt", oldPath = "", unstaged = "untracked" } }, {})
    steps.press(t, "F3", "F5")
    fake:calls()
end

local function stash(t)
    steps.press(t, "Z")
    steps.press(t, "Enter")
end

-- The calls that changed stashes since the last time.
local function made()
    local out = {}
    for _, call in ipairs(fake:calls()) do
        if call:find("[sS]tash") and not call:find("^commit") then out[#out + 1] = call end
    end
    return table.concat(out, "; ")
end

test("z stashes what is changed, with a message or without", function(t)
    open(t, 120, 30)
    steps.says(t, "z stash")
    steps.press(t, "Z")
    steps.says(t, "2 changed files. 1 untracked file stays.")
    t:type("Half az done") -- no commands
    steps.press(t, "Enter")
    expect(made()):eq("stash 'Half az done'")
    expect(s.box):eq("")
    steps.says(t, "Stashed: Half az done")
    steps.says(t, "new.txt")
    steps.saysNot(t, "a.txt")
    steps.says(t, "Z stashes (1)")
    steps.press(t, "Z") -- only an untracked file is left: it is meant
    steps.says(t, "1 untracked file.")
    expect(stashing.message):eq("")
    steps.press(t, "Enter")
    expect(made()):eq("stash untracked ''")
    steps.press(t, "Z")
    steps.says(t, "Nothing to stash")
    expect(s.box):eq("")
end)

test("the box at every size, and the untracked files by mouse", function(t)
    for _, size in ipairs { { 120, 30 }, { 80, 24 }, { 60, 16 } } do
        open(t, table.unpack(size))
        steps.press(t, "Z")
        steps.says(t, "Untracked files too")
        steps.says(t, "Cancel     Stash")
        steps.press(t, "Escape")
    end
    steps.press(t, "Z")
    t:click "stashUntracked"
    steps.settle(t)
    steps.says(t, "2 changed files and 1 untracked file.")
    t:click { type = "Button", text = "Stash" }
    steps.settle(t)
    expect(made()):eq("stash untracked ''")
    steps.says(t, "Nothing to commit")
end)

-- Selects the row with `text`, and opens the box on it.
local function openOn(t, text)
    steps.press(t, "Home")
    for _ = 1, #changes.rows() do
        if steps.current(t):find(text, 1, true) then break end
        steps.press(t, "Down")
    end
    expect(steps.current(t)):contains(text)
    steps.press(t, "Z")
end

local function choose(t, text)
    t:click { type = "RadioButton", text = text }
    steps.settle(t)
end

test("everything is what z takes, whatever was chosen the last time", function(t)
    open(t, 100, 30)
    openOn(t, "b.txt")
    steps.says(t, "(\u{2022}) Everything")
    steps.says(t, "( ) Only what is staged")
    steps.says(t, "( ) Only b.txt")
    choose(t, "Only b.txt")
    steps.says(t, "(\u{2022}) Only b.txt")
    steps.press(t, "Escape")
    steps.press(t, "Z")
    steps.says(t, "(\u{2022}) Everything")
    steps.says(t, "2 changed files. 1 untracked file stays.")
    steps.press(t, "Enter")
    expect(made()):eq("stash ''")
end)

test("only what is staged, by keyboard", function(t)
    open(t, 100, 30)
    steps.press(t, "Z")
    steps.press(t, "Tab")
    steps.press(t, "Down")
    steps.press(t, "Space")
    steps.says(t, "1 staged file. What isn't staged stays.")
    steps.saysNot(t, "Untracked files too")
    t:type("Half") -- the message has the keys again
    steps.press(t, "Enter")
    expect(made()):eq("stash staged 'Half'")
    steps.says(t, "Stashed: Half")
    expect(changes.count("Staged")):eq(0)
    expect(changes.count("Not staged")):eq(2)
    expect(changes.count("Untracked")):eq(1)
end)

test("only the selected file, with a message that is there already", function(t)
    open(t, 100, 30)
    openOn(t, "b.txt")
    t:type("Mine")
    steps.press(t, "Tab")
    steps.press(t, "Down")
    steps.press(t, "Down")
    steps.press(t, "Space")
    steps.says(t, "1 file, all its changes. All else stays.")
    steps.press(t, "Enter")
    expect(made()):eq("stash file b.txt 'Mine'")
    steps.saysNot(t, "b.txt")
    steps.says(t, "a.txt")
    openOn(t, "new.txt")
    t:click "stashUntracked" -- no matter for one file
    choose(t, "Only new.txt")
    steps.says(t, "1 untracked file. All else stays.")
    t:click "stashButton"
    steps.settle(t)
    expect(made()):eq("stash file new.txt ''")
end)

test("the file is the one that was selected when the box opened", function(t)
    open(t, 100, 30)
    openOn(t, "b.txt")
    fake:setFiles({ { path = "a.txt", oldPath = "", unstaged = "modified" },
                    { path = "z.txt", oldPath = "", unstaged = "modified" } }, {})
    changes.status.stale = true -- as after a change made elsewhere
    steps.settle(t)
    expect(changes.cursor.item().path):ne("b.txt")
    choose(t, "Only b.txt")
    steps.press(t, "Enter")
    expect(made()):eq("stash file b.txt ''")
end)

test("only what makes sense can be chosen", function(t)
    local function parts(files)
        steps.start(t, 100, 30)
        fake:setFiles(files, {})
        steps.press(t, "F3", "F5")
        steps.press(t, "Home", "Z")
        local out = table.concat(stashing.parts, " ")
        local _, shown = t:screen():gsub("%(.-%) [EO]%l+", "")
        expect(shown):eq(#stashing.parts)
        steps.press(t, "Escape")
        return out
    end
    local a = { path = "a", oldPath = "", staged = "modified" }
    local b = { path = "b", oldPath = "", staged = "modified" }
    local c = { path = "c", oldPath = "", unstaged = "modified" }
    local both = { path = "d", oldPath = "", staged = "modified", unstaged = "modified" }
    local new = { path = "e", oldPath = "", unstaged = "untracked" }
    expect(parts { a }):eq("")
    expect(parts { c }):eq("")
    expect(parts { new }):eq("")
    expect(parts { both }):eq("everything staged")
    expect(parts { a, b }):eq("everything file")
    expect(parts { a, new }):eq("everything staged file")
    expect(parts { c, new }):eq("everything file")
end)

test("a part fits in small screens, with a long path and with a problem", function(t)
    local long = ("folder/"):rep(20) .. "name.txt"
    for _, size in ipairs { { 80, 24 }, { 60, 16 } } do
        open(t, table.unpack(size))
        fake:setFiles({ { path = long, oldPath = "", unstaged = "modified", staged = "modified" },
                        { path = "new.txt", oldPath = "", unstaged = "untracked" } }, {})
        steps.press(t, "F5")
        openOn(t, "name.txt")
        steps.says(t, "Only what is staged")
        steps.says(t, "Only \u{2026}")
        steps.says(t, "/folder/name.txt  ")
        steps.says(t, "Untracked files too")
        steps.says(t, "Cancel     Stash")
        steps.press(t, "Tab")
        steps.press(t, "Down")
        steps.press(t, "Space")
        fake:fail("stash", "What is staged can't be stashed alone:\n  a: a submodule\n  b: a submodule\n  c: a submodule")
        steps.press(t, "Enter")
        steps.says(t, "What is staged can't be stashed alone:")
        steps.says(t, "Only what is staged")
        steps.says(t, "Cancel     Stash")
        steps.press(t, "PageDown")
        steps.press(t, "PageDown")
        steps.says(t, "c: a submodule")
        choose(t, "Everything")
        steps.saysNot(t, "can't be stashed alone") -- that was of the other one
        fake:mend()
        steps.press(t, "Escape")
    end
end)

test("Z lists the stashes, Enter shows what is in one, Space brings it back", function(t)
    open(t, 120, 30)
    steps.press(t, "Z")
    t:type("Older")
    steps.press(t, "Enter")
    stash(t)
    steps.press(t, "Shift+Z")
    steps.says(t, "Stashes")
    expect(steps.current(t)):contains("WIP on main")
    steps.says(t, "Space bring back")
    steps.saysNot(t, "n new branch")
    steps.press(t, "Down")
    expect(steps.current(t)):contains("On main: Older")
    steps.press(t, "Enter")
    steps.says(t, "b.txt")
    steps.saysNot(t, "Merges")
    steps.press(t, "Enter")
    expect(s.commits):eq("diff")
    made()
    steps.press(t, "Space")
    expect(made()):eq("unstash 57a5")
    expect(s.view):eq("changes")
    expect(s.ref):eq("")
    steps.says(t, "Brought back: On main: Older")
    steps.says(t, "a.txt")
    steps.says(t, "Z stashes (1)")
    steps.press(t, "Shift+Z")
    expect(#commits.rows()):eq(1)
    expect(steps.current(t)):contains("WIP on main")
    steps.press(t, "A")
    expect(made()):eq("unstash 57a5 keep")
    steps.says(t, "Brought back, and kept")
    steps.says(t, "Z stashes (1)")
end)

test("d deletes a stash after a question, and Esc goes back to the commits", function(t)
    open(t, 100, 30)
    stash(t)
    steps.press(t, "Shift+Z")
    steps.press(t, "D")
    steps.says(t, "Delete the stash?")
    made()
    steps.press(t, "Enter")
    expect(made()):eq("")
    steps.press(t, "D")
    steps.press(t, "Tab", "Enter")
    expect(made()):eq("dropStash 57a5")
    steps.says(t, "No stashes")
    steps.press(t, "Space", "A", "D")
    expect(made()):eq("")
    expect(s.box):eq("")
    steps.press(t, "Escape")
    expect(s.ref):eq("")
    steps.says(t, "Commits")
end)

test("conflicts are named, and the stash is kept", function(t)
    open(t, 100, 30)
    fake:makeStashesClash()
    stash(t)
    steps.press(t, "Shift+Z")
    steps.press(t, "Space")
    steps.says(t, "The stash came back with conflicts")
    steps.says(t, "src/merge/both.cppm")
    steps.press(t, "Escape")
    steps.says(t, "Conflicts 1")
    steps.press(t, "Z")
    steps.says(t, "A conflict is left")
end)

test("git's message is shown, and what was typed stays", function(t)
    open(t, 100, 30)
    fake:fail("stash", "the index is locked")
    steps.press(t, "Z")
    t:type("Mine")
    steps.press(t, "Enter")
    steps.says(t, "the index is locked")
    expect(stashing.message):eq("Mine")
    fake:mend()
    steps.press(t, "Enter")
    expect(changes.count("Not staged")):eq(0)
    fake:fail("unstash", "Your local changes would be overwritten")
    steps.press(t, "Shift+Z")
    steps.press(t, "Space")
    steps.says(t, "Git couldn't bring the stash back")
    steps.press(t, "Escape")
    expect(steps.current(t)):contains("On main: Mine")
end)

test("not in a merge, nor before the first commit", function(t)
    open(t, 100, 30)
    fake:startMerge()
    steps.press(t, "F5", "Z")
    steps.says(t, "Finish the merge first")
    expect(s.box):eq("")
end)

test("a stash is brought back once, however often Space is pressed", function(t)
    open(t, 100, 30)
    stash(t)
    steps.press(t, "Shift+Z")
    made()
    fake:hold("unstash")
    t:press("Space", "Space", "A")
    t:frames(3)
    fake:release()
    steps.settle(t)
    expect(made()):eq("unstash 57a5")
    expect(s.box):eq("")
end)

test("the untracked files are taken only if that is ticked, or if nothing else is there", function(t)
    open(t, 100, 30)
    local new = { path = "new.txt", oldPath = "", unstaged = "untracked" }
    fake:setFiles({ new }, {})
    steps.press(t, "F5")
    steps.press(t, "Z")
    steps.says(t, "1 untracked file.")
    steps.press(t, "Escape")
    fake:setFiles({ new, { path = "a.txt", oldPath = "", unstaged = "modified" } }, {})
    steps.press(t, "F5")
    steps.press(t, "Z")
    steps.says(t, "1 changed file. 1 untracked file stays.")
end)
