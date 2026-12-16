-- Steps the tests share (`local steps = require "steps"`).
local app = require "lib.app"
local branches = require "lib.branches"
local changes = require "lib.changes"
local commit = require "lib.commit"
local commits = require "lib.commits"
local repo = require "lib.repo"
local work = require "lib.work"

local M = { state = app.state }

local LOADERS = { repo.info, commits.page, commits.nextPage, commit.details, commit.diff, changes.status, changes.diff,
                  branches.refs }

-- What the app asks git once, for a question or a box. The tests' `git` counts those that aren't answered yet.
local ONCE = { pushPlan = true, distance = true, onlyIn = true, revertPlan = true, lastCommit = true,
               preparedMessage = true }
local awaited = 0
local real = git
local function answered() awaited = awaited - 1 end
_G.git = setmetatable({}, { __index = function(_, name)
    local member = real[name]
    if type(member) ~= "function" then return member end
    return function(_, ...)
        local answer = member(real, ...)
        if ONCE[name] then
            awaited = awaited + 1
            answer:next(answered, answered)
        end
        return answer
    end
end })

--- Until everything asked for is there (the time a key has to stay the same included) and drawn.
function M.settle(t)
    t:frames(2)
    t:waitUntil(function()
        for _, loader in ipairs(LOADERS) do
            if loader.pending then return false end
        end
        return awaited == 0 and work.doing() == ""
    end, 5000, "git's answers")
    t:frames(3)
end

--- Starts at `columns` x `rows` with the commits there.
function M.start(t, columns, rows)
    t:resize((columns or 80) * 8, (rows or 24) * 16)
    M.settle(t)
end

--- The calls of git since the last time whose name starts with one of the texts, or all: "stage a.txt; stage b.txt".
function M.calls(...)
    local starts, out = { ... }, {}
    for _, call in ipairs(fake:calls()) do
        local fits = #starts == 0
        for _, start in ipairs(starts) do fits = fits or call:sub(1, #start) == start end
        if fits then out[#out + 1] = call end
    end
    return table.concat(out, "; ")
end

--- The files of a section in Changes: "a.txt b.txt".
function M.section(title)
    local out = {}
    for _, row in ipairs(changes.rows()) do
        if row.section == title then out[#out + 1] = row.path end
    end
    return table.concat(out, " ")
end

--- Selects a file in Changes; without `path` the first one of the section.
function M.toFile(t, title, path)
    changes.cursor.find(function(row) return row.section == title and (not path or row.path == path) end)
    t:frames(2)
end

--- Presses the keys, and waits after each one for what it asks for: on a busy computer git's answer takes many frames.
function M.press(t, ...)
    for _, key in ipairs { ... } do
        t:press(key)
        M.settle(t)
    end
end

--- The screen's line `n`, from the end for a negative one.
function M.line(t, n)
    local lines = {}
    for line in (t:screen() .. "\n"):gmatch("(.-)\n") do lines[#lines + 1] = line end
    return lines[n < 0 and #lines + 1 + n or n]
end

--- The line with the mark of the current row in the part with the keys, without the mark; "" for none.
function M.current(t, list)
    for line in t:screen(list):gmatch("[^\n]+") do
        local current = line:match("\u{258C}(.*)")
        if current and not line:find("^ Search") then return current end -- not the search field's edge
    end
    return ""
end

--- Clicks the hint `hint` in the line at the bottom, as a key's hint says it ("push").
function M.clickHint(t, hint) t:click { type = "KeyHints", part = hint } end

--- Whether the screen says `text`.
function M.says(t, text) expect(t:screen()):contains(text) end
function M.saysNot(t, text) expect(t:screen():find(text, 1, true), text):eq(nil) end

return M
