-- The line at the bottom: the keys that work now, the most useful first, as many as fit. And where the keys work: a box
-- has its own, and the window's rest under it but for those that work in a box too.
local steps = require "steps"
local s = steps.state

local function last(t) return steps.line(t, -1) end

test("the line says the keys of each view, the most useful first", function(t)
    steps.start(t, 100, 30)
    expect(last(t)):contains(" \u{2191}\u{2193} move  Enter open  Ctrl+Q quit  ? help ")
    steps.press(t, "F3", "DownArrow")
    expect(last(t)):contains(" \u{2191}\u{2193} move  Space unstage  Enter diff  Ctrl+Q quit  ? help  ")
    expect(last(t)):contains("? help  a stage all  r revert  R revert all")
    steps.toFile(t, "Not staged")
    steps.press(t, "Enter")
    expect(last(t)):contains(" \u{2191}\u{2193} move  Space stage block  Esc back  Ctrl+Q quit  v mark lines  ? help  ")
    steps.press(t, "F4")
    expect(last(t)):contains(" \u{2191}\u{2193} move  Enter commits  Ctrl+Q quit  ? help  p pull  P push  f fetch  n new branch ")
end)

test("a narrow screen has quit before Enter, a wide one the theme too", function(t)
    steps.start(t, 60, 16)
    steps.press(t, "F3")
    expect(last(t)):contains(" \u{2191}\u{2193} move  Space mark resolved  Ctrl+Q quit  Enter diff")
    steps.start(t, 140, 30)
    steps.press(t, "F2")
    expect(last(t)):contains(" Enter open  Ctrl+Q quit ")
    expect(last(t)):contains("  F5 reload  F6 light or dark")
end)

test("a search, a box and the help say their own keys", function(t)
    steps.start(t)
    steps.press(t, "Slash")
    expect(last(t)):contains(" Enter to the list  Esc end search  \u{2191}\u{2193} move  Ctrl+Q quit")
    steps.press(t, "Escape", "N")
    expect(s.box):eq("branch")
    expect(last(t)):contains(" Enter create  Tab next  Esc close  Ctrl+Q quit")
    steps.press(t, "Escape", "F1")
    expect(last(t)):contains(" \u{2191}\u{2193} scroll  Esc close  Ctrl+Q quit")
    steps.press(t, "Escape")
    expect(last(t)):contains(" \u{2191}\u{2193} move  Enter open ")
end)

test("in a box the window's keys rest, from the frame it opens; F6 works there too", function(t)
    steps.start(t)
    fake:removeMarkers()
    steps.press(t, "F3", "Space") -- the conflict's file, resolved
    t:press("C", "F2", "F4") -- before the box has shown
    steps.settle(t)
    expect(s.box):eq("commit")
    expect(s.view):eq("changes")
    local active = {}
    for _, key in ipairs(ui.shortcuts()) do active[key.keys[1]] = true end
    expect(active.F6):eq(true)
    expect(active.F2):eq(nil)
    local dark = isDark()
    steps.press(t, "F6")
    expect(isDark()):eq(not dark)
    expect(s.box):eq("commit")
    steps.press(t, "F6", "Escape")
    expect(s.box):eq("")
    steps.press(t, "F2")
    expect(s.view):eq("commits")
end)
