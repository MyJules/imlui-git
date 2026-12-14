-- The changes of the repository, one after the other.
local app = require "lib.app"
local changes = require "lib.changes"
local steps = require "steps"
local work = require "lib.work"

local function never(text) error(text) end

-- A job that only notes when it begins and ends.
local function job(name, log, done)
    return {
        doing = name, failed = never,
        ask = function()
            log[#log + 1] = "ask " .. name
            return git:info()
        end,
        done = function()
            log[#log + 1] = "done " .. name
            if done then done() end
        end,
    }
end

test("a job that another one asks for at its end is done once, after it", function(t)
    steps.start(t)
    local log = {}
    work.run(job("one", log, function() work.run(job("three", log)) end))
    work.run(job("two", log))
    steps.settle(t)
    expect(log):eq { "ask one", "done one", "ask two", "done two", "ask three", "done three" }
end)

test("a mistake in what a job does at its end holds nothing up", function(t)
    steps.start(t)
    local log = {}
    t:expectError("a mistake", function()
        work.run(job("one", log, function() error("a mistake") end))
        work.run(job("two", log))
        steps.settle(t)
    end)
    expect(log):eq { "ask one", "done one", "ask two", "done two" }
    expect(work.doing()):eq("")
end)

test("what isn't done because of a failure before it is named", function(t)
    steps.start(t, 100, 30)
    steps.press(t, "F3", "Down")
    fake:hold("unstage")
    t:press("Space")
    t:frames(2)
    changes.cursor.find(function(row) return row.path == "docs/notes.md" end)
    t:press("R")
    t:waitUntil(function() return app.state.box == "question" end, 5000, "the question")
    t:press("Tab", "Enter")
    t:frames(2)
    fake:fail("unstage", "the index is locked")
    fake:release()
    steps.settle(t)
    steps.says(t, "the index is locked")
    steps.says(t, "So this wasn't done either: Reverting.")
end)
