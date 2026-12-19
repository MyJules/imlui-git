-- The header of a repository opened from a folder of repositories, whose tabs have one more: back to the list.
local session = require "lib.session"

-- Until what the repository shows is read, and drawn.
local function settle(t)
    t:frames(3)
    t:waitUntil(function()
        if not session.tree or not session.isInRepository() then return false end
        local repo, work = require "lib.repo", require "lib.work"
        local changes, commits = require "lib.changes", require "lib.commits"
        return not repo.info.pending and not changes.status.pending and not commits.page.pending
            and work.doing() == ""
    end, 5000, "git's answers")
    t:frames(4)
end

local function resize(t, columns)
    t:resize(columns * 8, 24 * 16)
    settle(t)
end

local function firstLine(t) return (t:screen() .. "\n"):match("(.-)\n"):gsub("%s+$", "") end

test("the header fits in one line at every width: the branch and the folder's name give way", function(t)
    t:resize(130 * 8, 24 * 16)
    t:frames(3)
    t:waitUntil(function() return session.tree ~= nil end, 5000, "the list")
    t:frames(3)
    t:press("Down") -- engine, which has an upstream
    t:frames(3)
    t:press("Enter")
    settle(t)
    fake:of("engine")
    local long = "feature/a-branch-whose-name-is-much-too-long-for-the-header"
    fake:callBranch(long)
    t:press("F5")
    settle(t)
    expect(firstLine(t)):contains(long)
    for columns = 42, 130 do -- with fewer the two can't give way enough
        resize(t, columns)
        local first = firstLine(t)
        expect(first, columns):contains(" \u{2191}2 \u{2193}1")
        expect(first:sub(-2) == "F4" or first:sub(-11) == "F4 Branches", first):eq(true)
        expect(first:find("F1", 1, true) ~= nil, first):eq(true)
        if first:find("Commits", 1, true) then expect(first, columns):contains("F1 Repos  F2 Commits") end
        if first:find("origin/", 1, true) then expect(first):contains("  origin/main") end
    end
    resize(t, 59)
    expect(firstLine(t)):contains("F1  F2  F3  F4")
end)

test("the place among the repositories shows beside a long branch, before the upstream", function(t)
    t:resize(100 * 8, 24 * 16)
    t:frames(3)
    t:waitUntil(function() return session.tree ~= nil end, 5000, "the list")
    t:frames(3)
    t:press("Down")
    t:frames(3)
    t:press("Enter")
    settle(t)
    expect(firstLine(t)):contains("origin/main  2/5")
    fake:of("engine")
    fake:callBranch("feature/a-branch-whose-name-is-much-too-long-for-the-header")
    t:press("F5")
    settle(t)
    for columns = 80, 100 do
        resize(t, columns)
        local first = firstLine(t)
        expect(first, columns):contains("  2/5")
        expect(first, columns):contains("feature/")
        expect(first:sub(-11), first):eq("F4 Branches")
    end
end)
