-- Light and dark, kept between runs.
local steps = require "steps"

test("F6 switches the theme and remembers it", function(t)
    steps.start(t)
    expect(isDark()):eq(true)
    steps.press(t, "F6")
    expect(isDark()):eq(false)
    expect(ui.storage.read("look.lua")):eq("light")
    steps.press(t, "F6")
    expect(isDark()):eq(true)
end)
