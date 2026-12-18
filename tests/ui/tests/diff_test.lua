-- A file's diff.
local commit = require "lib.commit"
local steps = require "steps"

-- Opens the diff of the first commit's file `n`.
local function open(t, n, columns)
    steps.start(t, columns, 24)
    steps.press(t, "Enter")
    for _ = 2, n do t:press("DownArrow") end
    steps.press(t, "Enter")
end

test("the lines with their numbers and signs", function(t)
    open(t, 1, 100)
    steps.says(t, " 10  10  public:")
    steps.says(t, " 11     -    void show(int width, int height);")
    steps.says(t, "     11 +    void show(Size size);")
    steps.says(t, "⋯ export class Window {")
    steps.says(t, " 12  13      // Breite und Höhe: 幅と高さ")
    t:resize(60 * 8, 24 * 16) -- one column of numbers
    steps.settle(t)
    steps.says(t, " 11 -    void show(int width, int height);")
end)

test("long lines move sideways and come back", function(t)
    open(t, 1)
    steps.saysNot(t, "the end")
    for _ = 1, 16 do t:press("RightArrow") end
    t:frames(2)
    steps.says(t, "xxxthe end\";")
    steps.says(t, "from column 129")
    for _ = 1, 40 do t:press("RightArrow") end
    expect(commit.diff.column):lt(200)
    for _ = 1, 40 do t:press("LeftArrow") end
    t:frames(2)
    expect(commit.diff.column):eq(0)
    steps.says(t, "public:")
end)

test("a line of tabs moves to its end", function(t)
    open(t, 5)
    for _ = 1, 40 do t:press("RightArrow") end
    t:frames(2)
    steps.says(t, "after the tabs")
end)

test("a line of letters that take two bytes moves to its end, and not further", function(t)
    open(t, 9)
    for _ = 1, 40 do t:press("RightArrow") end
    t:frames(2)
    steps.says(t, "кінець")
    expect(commit.diff.column):eq(86) -- 106 letters, of which 20 stay
end)

test("the next file's diff starts at its top left", function(t)
    open(t, 1)
    steps.press(t, "PageDown", "RightArrow", "Escape", "DownArrow", "Enter")
    expect(commit.diff.column):eq(0)
    steps.says(t, "⋯ export class Window {")
end)

test("a binary file and one without changed lines say so", function(t)
    open(t, 4)
    steps.says(t, "A binary file")
    steps.press(t, "Escape")
    steps.says(t, "binary")
    steps.press(t, "DownArrow", "DownArrow", "DownArrow", "DownArrow", "Enter")
    steps.says(t, "No lines changed")
end)

test("a very long diff ends with what is missing, and builds only what shows", function(t)
    steps.start(t)
    steps.press(t, "DownArrow", "Enter", "Enter")
    steps.says(t, "export class Window")
    steps.press(t, "End")
    steps.says(t, "The diff goes on: these are its first 20008 lines.")
    steps.press(t, "PageUp")
    steps.saysNot(t, "The diff goes on")
    expect(t:count { type = "Text", within = "commits_diff" }):lt(80)
    steps.press(t, "Home", "DownArrow")
    expect(commit.diff.cursor.list.firstVisibleIndex):eq(2)
end)

test("the diffs of the views are moved sideways each on its own", function(t)
    steps.start(t)
    steps.press(t, "F3")
    steps.press(t, "Enter")
    steps.press(t, "F2")
    steps.press(t, "Enter")
    steps.press(t, "Enter")
    steps.press(t, "RightArrow", "RightArrow")
    steps.says(t, "from column 17")
    steps.press(t, "F3")
    steps.says(t, "public:")
    steps.saysNot(t, "from column")
    steps.press(t, "F2")
    steps.says(t, "from column 17")
end)
