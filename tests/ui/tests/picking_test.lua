-- Staging and unstaging parts of a file, in its diff.
local changes = require "lib.changes"
local steps = require "steps"
local work = require "lib.work"
local s = steps.state

local NOTES = [[
@@ 10 # Start
 intro
-old one
-old two
+new one
+new two
 between
+alone
 end of it
@@ 50 # More
 before
+added below
 }
\No newline at end of file]]

-- In the diff of docs/notes.md, which has the text `patch`.
local function open(t, patch, staged, columns, rows)
    fake:setFiles({ { path = "docs/notes.md", oldPath = "", unstaged = "modified" },
                    { path = "src/last.cpp", oldPath = "", unstaged = "modified" } }, {})
    fake:setDiff("docs/notes.md", patch or NOTES, staged or false)
    steps.start(t, columns, rows)
    steps.press(t, "F3")
    changes.cursor.find(function(row) return row.path == "docs/notes.md" end)
    steps.press(t, "Enter")
    fake:calls()
end

-- The lines Space would take, by their bar.
local function taken(t)
    local out = {}
    for line in t:screen():gmatch("[^\n]+") do
        local text = line:match("\u{2590}[%s%d]*(.*)")
        if text then out[#out + 1] = text end
    end
    return table.concat(out, "|")
end

-- The current line's sign and text.
local function at(t)
    return (steps.current(t, "changes_diff"):gsub("^\u{2590}", ""):gsub("^\u{2502}", ""):gsub("^[%s%d]+", ""))
end

local function to(t, text)
    for i, line in ipairs(changes.diff.lines()) do
        if line.text == text then changes.diff.cursor.to(i) end
    end
    t:frames(2)
end

-- The lines of a diff that are changed, as git has them now.
local function diff(t, staged, path)
    local lines = {}
    git:workDiff(path or "docs/notes.md", staged):next(function(value)
        for _, line in ipairs(value.lines) do
            if line.kind == "added" or line.kind == "deleted" then
                lines[#lines + 1] = (line.kind == "added" and "+" or "-") .. line.text
            end
        end
        lines.done = true
    end)
    t:waitUntil(function() return lines.done end, 5000, "the diff")
    return table.concat(lines, "|")
end

local function picks()
    local n = 0
    for _, call in ipairs(fake:calls()) do
        if call:find("stageLines", 1, true) then n = n + 1 end
    end
    return n
end

test("Space stages the block at the cursor, then the next one, and goes on to the next file after the last", function(t)
    open(t)
    expect(taken(t)):eq("-old one|-old two|+new one|+new two")
    steps.says(t, "Space stage block")
    steps.press(t, "Space")
    expect(diff(t, true)):eq("-old one|-old two|+new one|+new two")
    expect(at(t)):eq("+alone")
    expect(taken(t)):eq("+alone")
    steps.press(t, "Space")
    expect(at(t)):eq("+added below")
    expect(s.changes):eq("diff")
    steps.press(t, "Space")
    expect(diff(t, false)):eq("")
    expect(s.changes):eq("diff")
    steps.says(t, "src/last.cpp")
    expect(at(t)):contains("-    void show(int width, int height);")
end)

test("after the last change of all the keys go back to the list", function(t)
    open(t, "@@ 1\n+only")
    fake:setDiff("src/last.cpp", "@@ 1\n+only", false)
    changes.cursor.find(function(row) return row.path == "src/last.cpp" end)
    steps.settle(t)
    steps.press(t, "Space")
    expect(diff(t, true, "src/last.cpp")):eq("+only")
    steps.says(t, "docs/notes.md") -- the one before, as there is none below
    steps.press(t, "Space")
    expect(diff(t, true)):eq("+only")
    expect(s.changes):eq("files")
    steps.says(t, "Staged 2")
end)

test("on a line without a change it is the whole hunk, on a note nothing", function(t)
    open(t)
    to(t, "between")
    expect(taken(t)):eq("-old one|-old two|+new one|+new two|+alone")
    steps.says(t, "Space stage hunk")
    to(t, "# Start")
    expect(taken(t)):eq("-old one|-old two|+new one|+new two|+alone")
    to(t, "No newline at end of file")
    expect(taken(t)):eq("")
    steps.saysNot(t, "Space stage")
    steps.press(t, "Space")
    expect(picks()):eq(0)
    to(t, "intro")
    steps.press(t, "Space")
    expect(diff(t, true)):eq("-old one|-old two|+new one|+new two|+alone")
    expect(at(t)):eq("+added below")
end)

test("a missing newline at the end doesn't part a block", function(t)
    open(t, "@@ 1\n a\n-b\n\\No newline at end of file\n+c\n\\No newline at end of file")
    expect(taken(t)):eq("-b|+c")
    to(t, "c")
    expect(taken(t)):eq("-b|+c")
end)

test("v marks lines: one, or all up to where the cursor goes", function(t)
    open(t)
    steps.says(t, "v mark lines")
    steps.press(t, "DownArrow", "V")
    expect(taken(t)):eq("-old two")
    steps.says(t, "Space stage lines")
    steps.says(t, "Esc unmark")
    steps.press(t, "Space")
    expect(diff(t, true)):eq("-old two")
    expect(at(t)):eq("+new one")
    steps.says(t, "Space stage block")
    to(t, "new two")
    steps.press(t, "V", "J", "J", "J")
    expect(taken(t)):eq("+new two|+alone")
    expect(t:screen()):contains("\u{2502}") -- between them: marked, but nothing to take
    steps.press(t, "Space")
    expect(diff(t, true)):eq("-old two|+new two|+alone")
    to(t, "added below")
    steps.press(t, "V", "Home")
    expect(taken(t)):eq("-old one|+new one|+added below")
end)

test("Esc or v ends the marking, and Esc only then leaves the diff", function(t)
    open(t)
    steps.press(t, "V", "DownArrow", "V")
    steps.says(t, "Space stage block")
    steps.press(t, "V", "DownArrow", "Escape")
    steps.says(t, "Space stage block")
    expect(s.changes):eq("diff")
    to(t, "between")
    steps.press(t, "V")
    steps.saysNot(t, "Space stage")
    steps.press(t, "Space")
    steps.says(t, "None of the marked lines is added or deleted")
    expect(picks()):eq(0)
    steps.press(t, "Escape", "Escape")
    expect(s.changes):eq("files")
end)

test("what is staged is unstaged the same way, and the last of it leads back to the list", function(t)
    open(t, NOTES, true)
    steps.says(t, "Space unstage block")
    to(t, "between")
    steps.says(t, "Space unstage hunk")
    steps.press(t, "Space")
    expect(diff(t, true)):eq("+added below")
    expect(diff(t, false)):eq("-old one|-old two|+new one|+new two|+alone")
    expect(at(t)):eq("+added below")
    steps.says(t, "docs/notes.md")
    steps.press(t, "Space")
    expect(diff(t, true)):eq("")
    expect(s.changes):eq("files") -- not on to what isn't staged: one more Space would stage it again
    steps.saysNot(t, "Staged")
end)

test("after the last change of the diff the cursor goes to the nearest one above", function(t)
    open(t)
    to(t, "added below")
    steps.press(t, "Space")
    expect(at(t)):eq("+alone")
end)

test("a second Space waits for the new diff", function(t)
    open(t)
    fake:hold("stageLines")
    t:press("Space", "Space")
    t:frames(3)
    expect(work.doing()):eq("Staging")
    fake:release()
    fake:hold("workdiff") -- git did it, but the old diff still shows
    t:waitUntil(function() return work.doing() == "" end, 5000, "the pick")
    t:press("Space", "Space")
    t:frames(3)
    fake:release()
    steps.settle(t)
    expect(picks()):eq(1)
    expect(diff(t, true)):eq("-old one|-old two|+new one|+new two")
    steps.press(t, "Space")
    expect(diff(t, true)):eq("-old one|-old two|+new one|+new two|+alone")
end)

test("a pick from a file that has changed fails, and the new diff shows with the cursor where it was", function(t)
    open(t)
    to(t, "alone")
    fake:setDiff("docs/notes.md", "@@ 1\n+above\n" .. NOTES, false)
    steps.press(t, "Space")
    steps.says(t, "docs/notes.md has changed meanwhile")
    steps.says(t, "+above")
    expect(diff(t, true)):eq("")
    expect(at(t)):eq("+alone")
    steps.press(t, "Space")
    expect(diff(t, true)):eq("+alone")
end)

test("what git says of a failure shows, and the marking stays", function(t)
    open(t)
    steps.press(t, "V", "DownArrow")
    fake:fail("stageLines", "Unable to create 'index.lock'.\n\nAnother git process seems to be running.")
    steps.press(t, "Space")
    steps.says(t, "Git couldn't stage lines of docs/notes.md")
    fake:mend()
    steps.press(t, "Escape")
    expect(taken(t)):eq("-old one|-old two")
    steps.press(t, "Space")
    expect(diff(t, true)):eq("-old one|-old two")
end)

-- `count` lines of which every tenth is added, and what is put before them.
local function long(count, above)
    local lines = { "@@ 1" }
    for i = 1, above or 0 do lines[#lines + 1] = "+above " .. i end
    for i = 1, count do lines[#lines + 1] = (i % 10 == 0 and "+" or " ") .. (i % 10 == 3 and "}" or "line " .. i) end
    return table.concat(lines, "\n")
end

local function screenRow(t)
    local row = 0
    for line in t:screen("changes_diff"):gmatch("[^\n]+") do
        row = row + 1
        if line:find("\u{258C}", 1, true) then return row end
    end
end

test("a reload keeps the line, its place on the screen and the marking", function(t)
    open(t, long(200))
    to(t, "line 120")
    steps.press(t, "UpArrow", "UpArrow", "UpArrow", "UpArrow", "UpArrow", "V", "DownArrow", "DownArrow", "DownArrow",
        "DownArrow", "DownArrow")
    local row, screen = screenRow(t), t:screen()
    steps.press(t, "F5")
    expect(t:screen()):eq(screen)
    expect(taken(t)):eq("+line 120")
    fake:setDiff("docs/notes.md", long(200, 7), false)
    steps.press(t, "F5")
    expect(at(t)):eq("+line 120")
    expect(screenRow(t)):eq(row)
    steps.says(t, "Space stage lines") -- they are all there still
    expect(taken(t)):eq("+line 120")
    steps.press(t, "Space")
    expect(diff(t, true)):eq("+line 120")
end)

test("among lines that say the same the cursor stays on its own, and near one that is gone", function(t)
    open(t, long(200))
    changes.diff.cursor.to(1 + 123)
    t:frames(2)
    expect(at(t)):eq("}")
    fake:setDiff("docs/notes.md", long(200, 10), false)
    steps.press(t, "F5")
    expect(changes.diff.cursor.index):eq(1 + 10 + 123)
    to(t, "line 120")
    local shorter = long(200, 10):gsub("%+line 120\n", "")
    fake:setDiff("docs/notes.md", shorter, false)
    steps.press(t, "F5")
    expect(at(t)):contains("line 1")
    expect(math.abs(changes.diff.cursor.index - (1 + 10 + 120))):le(1)
end)

test("a file that has no changes for a while shows its first one when they come", function(t)
    open(t)
    local rows = { { path = "docs/notes.md", oldPath = "", unstaged = "modified" } }
    fake:setFiles(rows, {})
    fake:setDiff("docs/notes.md", "@@ 1\n same", false)
    steps.press(t, "F5")
    steps.says(t, "No lines changed")
    fake:setDiff("docs/notes.md", NOTES, false)
    steps.press(t, "F5")
    expect(at(t)):eq("-old one")
end)

test("a wheeled view stays where it is while the diff is read again", function(t)
    open(t, long(200))
    t:scroll("changes_diff", 30)
    t:frames(10)
    local top = changes.diff.lines()[changes.diff.cursor.list.firstVisibleIndex].text
    fake:setDiff("docs/notes.md", long(200, 12), false)
    steps.press(t, "F5")
    expect(changes.diff.lines()[changes.diff.cursor.list.firstVisibleIndex].text):eq(top)
end)

test("the keys and the mouse move the cursor, and the view follows", function(t)
    open(t, long(200))
    expect(at(t)):eq("+line 10")
    steps.press(t, "PageDown")
    expect(at(t)):eq("line 28")
    steps.press(t, "K", "J", "J")
    expect(at(t)):eq("line 29")
    steps.press(t, "End")
    expect(at(t)):eq("+line 200")
    steps.press(t, "PageUp")
    expect(at(t)):eq("line 182")
    steps.press(t, "Home")
    expect(at(t)):contains("\u{22EF}")
    t:click { textContains = "line 7" }
    steps.settle(t)
    expect(at(t)):eq("line 7")
    t:click { textContains = "line 7" } -- nothing deeper
    steps.settle(t)
    expect(at(t)):eq("line 7")
end)

test("a file of which no lines can be picked is taken whole, and the line of keys says so", function(t)
    open(t)
    fake:setFiles({ { path = "src/both.cpp", oldPath = "", unstaged = "conflicted" },
                    { path = "icon.png", oldPath = "", unstaged = "modified" },
                    { path = "module", oldPath = "", unstaged = "modified" } }, { "module" })
    steps.press(t, "F5")
    changes.cursor.find(function(row) return row.path == "src/both.cpp" end)
    s.changes = "diff"
    steps.settle(t)
    steps.says(t, "Space mark resolved")
    expect(taken(t)):eq("")
    steps.press(t, "V")
    steps.says(t, "This file is in conflict")
    changes.cursor.find(function(row) return row.path == "icon.png" end)
    steps.settle(t)
    steps.says(t, "Space stage file")
    steps.saysNot(t, "v mark lines")
    steps.press(t, "Space")
    expect(table.concat(fake:calls(), "; ")):contains("stage icon.png")
    steps.says(t, " module ")
    expect(s.changes):eq("diff")
    steps.says(t, "Space stage file")
    expect(taken(t)):contains("+    line 5 of the rest") -- all that is changed
    steps.press(t, "Space")
    expect(table.concat(fake:calls(), "; ")):contains("stage module")
    expect(s.changes):eq("files")
end)

test("an untracked file stays selected once a part of it is staged", function(t)
    open(t)
    fake:setFiles({ { path = "a.txt", oldPath = "", unstaged = "modified" },
                    { path = "new.txt", oldPath = "", unstaged = "untracked" } }, {})
    fake:setDiff("new.txt", "@@ 1\n+one\n+two\n+three", false)
    steps.press(t, "F5")
    changes.cursor.find(function(row) return row.path == "new.txt" end)
    steps.settle(t)
    steps.press(t, "Enter") -- the file whose diff had the keys is gone
    steps.press(t, "DownArrow", "V", "Space")
    expect(changes.cursor.item().path):eq("new.txt")
    expect(changes.cursor.item().section):eq("Not staged")
    expect(at(t)):eq("+three")
    expect(diff(t, true, "new.txt")):eq("+two")
end)

test("a pick that ends after another file was selected leaves that one alone", function(t)
    open(t, nil, false, 120, 30)
    fake:hold("stageLines")
    t:press("Space", "Escape", "DownArrow", "Enter")
    t:frames(3)
    local index = changes.cursor.item().path
    fake:release()
    steps.settle(t)
    expect(index):eq("src/last.cpp")
    expect(changes.cursor.item().path):eq("src/last.cpp")
    expect(changes.cursor.item().staged):eq(false)
    expect(at(t)):contains("void show(int width")
    expect(diff(t, true)):eq("-old one|-old two|+new one|+new two")
end)

test("in the list Space still takes the file, and the diff beside it shows no bar", function(t)
    open(t, nil, false, 120, 30)
    steps.press(t, "Escape")
    expect(taken(t)):eq("")
    steps.press(t, "Space")
    expect(table.concat(fake:calls(), "; ")):contains("stage docs/notes.md")
end)

test("small screens say what Space does, too", function(t)
    for _, size in ipairs { { 80, 24 }, { 60, 16 }, { 40, 10 } } do
        open(t, nil, false, table.unpack(size))
        steps.says(t, "Space stage block")
        expect(taken(t)):contains("+new two")
        if size[1] >= 60 then steps.says(t, "Ctrl+Q quit") end
        steps.press(t, "V", "DownArrow")
        steps.says(t, "Space stage lines")
        steps.press(t, "Escape", "Escape", "F2")
    end
end)

test("a very long diff builds only what shows, and one block of it can be taken", function(t)
    local lines = { "@@ 1" }
    for i = 1, 20000 do lines[#lines + 1] = "+line " .. i end
    open(t, table.concat(lines, "\n"))
    steps.press(t, "End", "PageUp", "UpArrow")
    expect(t:count { type = "Text", within = "changes_diff" }):lt(250)
    expect(changes.diff.cursor.index):eq(20001 - 18 - 1)
    steps.press(t, "V", "Space")
    expect(diff(t, true)):eq("+line 19981")
    expect(at(t)):eq("+line 19982")
end)

test("a pick that ends leaves the user where they went meanwhile", function(t)
    open(t)
    fake:hold("stageLines")
    t:press("Space")
    t:frames(2)
    to(t, "added below")
    t:press("V")
    t:frames(2)
    fake:release()
    steps.settle(t)
    expect(at(t)):eq("+added below")
    expect(changes.diff.markedFrom):eq(changes.diff.cursor.index)
    expect(taken(t)):eq("+added below")
end)

test("marked lines stay marked when others changed, and Space takes nothing once they did themselves", function(t)
    open(t)
    to(t, "new one")
    steps.press(t, "V")
    fake:setDiff("docs/notes.md", (NOTES:gsub("@@ 10 # Start\n", "@@ 10 # Start\n+above it\n")), false)
    steps.press(t, "F5")
    expect(taken(t)):eq("+new one")
    fake:setDiff("docs/notes.md", (NOTES:gsub("%+new one", "+another one")), false)
    steps.press(t, "F5")
    steps.says(t, "The marked lines have changed")
    expect(taken(t)):eq("")
    fake:calls()
    steps.press(t, "Space")
    expect(picks()):eq(0)
    steps.press(t, "DownArrow")
    expect(taken(t)):contains("+another one")
end)

test("when the file has gone the keys go to the list, not to another file's diff", function(t)
    open(t)
    fake:setFiles({ { path = "src/last.cpp", oldPath = "", unstaged = "modified" } }, {})
    steps.press(t, "F5")
    expect(s.changes):eq("files")
    steps.says(t, "docs/notes.md has no changes left to stage")
end)

test("a in the diff takes its file alone", function(t)
    open(t, nil, nil, 120, 30)
    steps.says(t, "a stage file")
    steps.press(t, "A")
    local staged = {}
    for _, call in ipairs(fake:calls()) do
        if call:find("^stage") then staged[#staged + 1] = call end
    end
    expect(table.concat(staged, "; ")):eq("stage docs/notes.md")
end)
