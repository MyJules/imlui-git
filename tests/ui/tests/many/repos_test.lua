-- A folder of repositories: docs and ui are clean, engine has changes, protocol is on no branch, tools is no
-- repository. The modules of a repository are others each time one is opened: they are asked for where they are used.
local list = require "lib.repos"
local session = require "lib.session"

-- Until the list is read, or the repository that was opened, and drawn.
local function settle(t)
    t:frames(3)
    t:waitUntil(function()
        if not session.tree then return false end
        if not session.isInRepository() then
            for _, line in ipairs(list.lines()) do
                if not line.known then return false end
            end
            return repos.doing == ""
        end
        local repo, work = require "lib.repo", require "lib.work"
        local changes, commits = require "lib.changes", require "lib.commits"
        return not repo.info.pending and not changes.status.pending and not commits.page.pending
            and work.doing() == ""
    end, 5000, "git's answers")
    t:frames(4)
end

local function start(t, columns, rows)
    t:resize((columns or 100) * 8, (rows or 24) * 16)
    settle(t)
end

local function press(t, ...)
    for _, key in ipairs { ... } do
        t:press(key)
        settle(t)
    end
end

local function says(t, text) expect(t:screen()):contains(text) end
local function saysNot(t, text) expect(t:screen():find(text, 1, true), text):eq(nil) end
local function box() return require("lib.app").state.box end

-- The screen's line that starts with the repository's name, in one piece.
local function lineOf(t, name)
    for line in t:screen("repos_list"):gmatch("[^\n]+") do
        local rest = line:match("^ " .. name .. "%s+(.*)$") or line:match("^\u{258C}" .. name .. "%s+(.*)$")
        if rest then return (rest:gsub("%s+", " "):gsub(" $", "")) end
    end
    return nil
end

-- The calls of git in the repository `name` since the last time, but for those that only read it.
local READS = { info = true, status = true, signs = true }
local function calls(name)
    fake:of(name)
    local out = {}
    for _, call in ipairs(fake:calls()) do
        if not READS[call] then out[#out + 1] = call end
    end
    return table.concat(out, "; ")
end

-- Presses the key, and waits for the box it asks in.
local function ask(t, key)
    t:press(key)
    t:waitUntil(function() return box() ~= "" end, 5000, "the question")
    t:frames(3)
end

test("each repository has a line: its branch, how far it is from its upstream, its changes", function(t)
    start(t)
    says(t, " work  5 repositories")
    expect(lineOf(t, "docs")):eq("main ↑2 ↓1 clean")
    expect(lineOf(t, "engine")):eq("main ↑2 ↓1 8 changed, 1 conflict")
    expect(lineOf(t, "protocol")):eq("detached at 77f9988f 8 changed, 1 conflict")
    expect(lineOf(t, "tools")):eq("not a git repository")
    expect(lineOf(t, "ui")):eq("main ↑2 ↓1 clean")
    says(t, "\u{258C}docs")
end)

test("what waits to be finished in one is said in its line", function(t)
    fake:of("ui")
    fake:startMerge()
    fake:of("docs")
    fake:setUnderWay("cherry-pick")
    start(t)
    press(t, "F5")
    expect(lineOf(t, "ui")):eq("main ↑2 ↓1 merge under way")
    expect(lineOf(t, "docs")):eq("main ↑2 ↓1 cherry-pick under way")
end)

test("a wide screen has the current one's changed files beside the list", function(t)
    start(t, 130)
    saysNot(t, "src/app/window.cppm")
    says(t, "Nothing to commit")
    press(t, "DownArrow")
    says(t, "M src/app/window.cppm")
    says(t, "! src/merge/both.cppm")
    says(t, "? scratch.txt")
    press(t, "End")
    says(t, "\u{258C}ui")
    saysNot(t, "src/app/window.cppm")
    t:resize(100 * 8, 24 * 16)
    press(t, "Home", "DownArrow")
    saysNot(t, "src/app/window.cppm")
end)

test("Enter opens a repository in its changes, a clean one in its commits; F1 and Esc lead back", function(t)
    start(t)
    press(t, "DownArrow", "Enter")
    says(t, " engine  main")
    says(t, "F1 Repos  F2 Commits  F3 Changes  F4 Branches")
    says(t, "Conflicts 1")
    expect(require("lib.app").state.view):eq("changes")
    expect(repos.open):eq(2)
    press(t, "F1")
    says(t, " work  5 repositories")
    says(t, "\u{258C}engine")
    expect(repos.open):eq(0)
    press(t, "End", "Enter")
    says(t, " ui  main")
    expect(require("lib.app").state.view):eq("commits")
    says(t, "Esc repositories")
    press(t, "Enter")
    saysNot(t, "Esc repositories") -- it goes back to the list of commits first
    press(t, "Escape", "Escape")
    says(t, "\u{258C}ui")
end)

test("F2, F3 and F4 open the repository in that view", function(t)
    start(t)
    press(t, "F4")
    says(t, "Branches and tags")
    says(t, " docs  main")
    press(t, "F1", "DownArrow", "F2")
    says(t, " engine  main")
    expect(require("lib.app").state.view):eq("commits")
    press(t, "F1", "F3")
    expect(require("lib.app").state.view):eq("changes")
end)

test("nothing of the repository before stays, and git is asked in the one that shows", function(t)
    fake:of("docs")
    fake:setFiles({ { path = "a.txt", oldPath = "", staged = "added" }, { path = "b.txt", oldPath = "",
                                                                            unstaged = "modified" },
                    { path = "c.txt", oldPath = "", unstaged = "modified" } }, {})
    start(t)
    press(t, "F5")
    calls("docs")
    calls("engine")
    press(t, "Enter", "DownArrow", "DownArrow", "Space")
    expect(calls("docs")):contains("stage c.txt")
    expect(calls("engine")):eq("")
    press(t, "c")
    expect(box()):eq("commit")
    t:type("Half written")
    press(t, "Escape", "F1", "DownArrow", "Enter")
    calls("docs")
    says(t, " engine  main")
    expect(box()):eq("")
    expect(require("lib.changes").cursor.item().path):eq("src/merge/both.cppm")
    expect(require("lib.writing").summary):eq("")
    press(t, "DownArrow", "Space")
    expect(calls("engine")):contains("unstage src/app/window.cppm")
    expect(calls("docs")):eq("")
    -- What was written in the first one is its own, and there again.
    press(t, "F1", "UpArrow", "Enter", "c")
    expect(require("lib.writing").summary):eq("Half written")
end)

test("while a change is made the repository stays open", function(t)
    start(t)
    press(t, "DownArrow", "Enter")
    fake:of("engine")
    fake:hold("stageAll")
    t:press("a")
    t:frames(3)
    t:press("F1")
    t:frames(3)
    says(t, "Staging: wait for it")
    expect(repos.open):eq(2)
    fake:release()
    settle(t)
    press(t, "F1")
    expect(repos.open):eq(0)
end)

test("p pulls every one that only has to move forward, and says what came of each", function(t)
    fake:of("ui")
    fake:setPull { result = "diverged", ahead = 2, behind = 3, files = {}, usual = "rebase", resolved = false }
    fake:of("docs")
    fake:setPull { result = "upToDate", ahead = 0, behind = 0, files = {}, usual = "merge", resolved = false }
    start(t)
    for _, name in ipairs { "docs", "engine", "protocol", "ui" } do calls(name) end
    press(t, "p")
    expect(calls("docs")):eq("fetch; integrate forward")
    expect(calls("engine")):eq("fetch; integrate forward")
    expect(calls("protocol")):eq("") -- on no branch
    expect(calls("ui")):eq("fetch; integrate forward") -- and no merge or rebase
    expect(lineOf(t, "docs")):eq("main up to date ↑2 clean")
    expect(lineOf(t, "engine")):eq("main 1 new commit ↑2 8 changed, 1 conflict")
    expect(lineOf(t, "protocol")):contains("no remote")
    expect(lineOf(t, "ui")):eq("main went apart: open it, p joins them ↑2 ↓1 clean")
    -- protocol had nothing to pull into: it isn't counted.
    says(t, "Pulled: 1 moved forward, 1 up to date, 1 went apart, 1 failed")
end)

test("p makes no merge commit where the config asks for one", function(t)
    fake:of("docs")
    fake:setPull { result = "notForward", ahead = 0, behind = 1, files = {}, usual = "merge", resolved = false }
    start(t)
    calls("docs")
    press(t, "p")
    expect(calls("docs")):eq("fetch; integrate forward")
    expect(lineOf(t, "docs")):eq("main its config asks for a merge commit ↑2 ↓1 clean")
    says(t, "Pulled: 2 moved forward, 1 not pulled, 1 failed")
end)

test("a pull says how far it is, and Esc stops it", function(t)
    start(t)
    fake:of("engine")
    fake:hold("fetch")
    t:press("p")
    t:waitUntil(function() return (lineOf(t, "engine") or ""):find("Pulling", 1, true) ~= nil end, 5000, "the pull")
    expect(lineOf(t, "engine")):contains("Pulling: Receiving objects: 42%")
    says(t, " Pulling all... ")
    says(t, "Esc stop")
    saysNot(t, "pull all")
    t:press("p")
    t:frames(3)
    says(t, "Pulling: wait for it, or stop it with Esc")
    t:press("Escape")
    settle(t)
    says(t, "Pulling was stopped")
    expect(lineOf(t, "engine")):contains("stopped")
    expect(calls("engine")):eq("fetch")
    fake:release()
    press(t, "p")
    expect(lineOf(t, "engine")):contains("1 new commit")
end)

test("one whose changes a pull would overwrite is left as it is, and git's words are beside the list", function(t)
    start(t, 130)
    fake:of("engine")
    fake:fail("integrate", "error: Your local changes to the following files would be overwritten by merge:\n"
        .. "\tsrc/app/window.cppm\nPlease commit your changes or stash them before you merge.")
    press(t, "p", "DownArrow")
    expect(lineOf(t, "engine")):eq("main would overwrite your changes ↑2 ↓1 8 changed, 1 conflict")
    says(t, "Pulled: 2 moved forward, 1 not pulled, 1 failed")
    says(t, "Please commit your changes")
end)

test("a long result leaves the branch its place", function(t)
    fake:of("ui")
    fake:setPull { result = "diverged", ahead = 12, behind = 345, files = {}, usual = "merge", resolved = false }
    start(t, 60, 12)
    press(t, "p")
    expect(lineOf(t, "ui")):eq("main went apart:… ↑2 ↓1 clean")
    t:resize(100 * 8, 12 * 16)
    t:frames(3)
    expect(lineOf(t, "ui")):eq("main went apart: open it, p joins them ↑2 ↓1 clean")
end)

test("f fetches in every one; what git said of one that failed is beside the list", function(t)
    start(t, 130)
    fake:of("engine")
    fake:fail("fetch", "fatal: unable to access 'https://example.com/engine.git/'\nCould not resolve host: example.com")
    for _, name in ipairs { "docs", "engine", "ui" } do calls(name) end
    press(t, "f")
    expect(calls("docs")):eq("fetch all")
    expect(calls("ui")):eq("fetch all")
    expect(lineOf(t, "docs")):eq("main nothing new ↑2 ↓1 clean")
    expect(lineOf(t, "engine")):contains("main unable to access")
    expect(lineOf(t, "protocol")):contains("no remote")
    says(t, "Fetched: 2 with nothing new, 2 failed")
    press(t, "DownArrow")
    says(t, "Could not resolve host: example.com")
    says(t, "M src/app/window.cppm") -- its files too
end)

test("P says what would go where in each, and pushes it once that is confirmed", function(t)
    fake:of("ui")
    fake:setReplaced(3, 1)
    fake:of("docs")
    fake:setRemotes({ "origin" }, false)
    start(t)
    for _, name in ipairs { "docs", "engine", "protocol", "ui" } do calls(name) end
    ask(t, "Shift+P")
    says(t, "Push 2 repositories?")
    says(t, "docs: publish main to origin/main, 2 commits")
    says(t, "engine: 2 commits to origin/main")
    says(t, "ui: not pushed, origin/main has 3 commits more: pull first")
    saysNot(t, "protocol:")
    press(t, "Escape")
    for _, name in ipairs { "docs", "engine", "ui" } do expect(calls(name)):eq("pushPlan") end
    ask(t, "Shift+P")
    press(t, "Enter")
    expect(calls("docs")):eq("pushPlan; push main origin/main publish")
    expect(calls("engine")):eq("pushPlan; push main origin/main")
    expect(calls("ui")):eq("pushPlan")
    expect(lineOf(t, "docs")):contains("published to origin/main")
    expect(lineOf(t, "engine")):eq("main pushed 2 commits ↓1 8 changed, 1 conflict")
    says(t, "Pushed: 1 updated, 1 published")
end)

test("P pushes a branch to another remote that hasn't it yet, also one with no new commits", function(t)
    fake:of("ui")
    fake:setApart(0, 2)
    fake:of("docs")
    fake:setApart(0, 0)
    fake:pushElsewhere("fork")
    start(t)
    for _, name in ipairs { "docs", "engine", "ui" } do calls(name) end
    ask(t, "Shift+P")
    says(t, "docs: main to fork/main, new there, 0 commits")
    fake:of("ui")
    press(t, "Enter")
    expect(calls("docs")):eq("pushPlan; push main fork/main")
    expect(lineOf(t, "docs")):contains("pushed to fork/main")
end)

test("P tells to fetch, not to pull, where another remote than the upstream's has more", function(t)
    fake:of("ui")
    fake:setReplaced(3, 1)
    fake:pushElsewhere("fork")
    start(t)
    ask(t, "Shift+P")
    says(t, "ui: not pushed, fork/main has 3 commits more: fetch first")
end)

test("P says so when no repository has something to push", function(t)
    for _, name in ipairs { "docs", "engine", "ui" } do
        fake:of(name)
        fake:setApart(0, 1)
    end
    start(t)
    t:press("Shift+P")
    t:waitUntil(function() return t:screen():find("Nothing to push", 1, true) ~= nil end, 5000, "the answer")
    says(t, "Nothing to push: the remotes have everything already")
    expect(box()):eq("")
    fake:of("ui")
    fake:setApart(1, 2)
    fake:setReplaced(2, 2)
    ask(t, "Shift+P")
    says(t, "Nothing can be pushed")
    says(t, "ui: not pushed, origin/main has 2 commits more: pull first")
end)

test("what is changed in one elsewhere shows by itself", function(t)
    for _, name in ipairs { "docs", "engine", "protocol", "ui" } do
        fake:of(name)
        fake:watch()
    end
    start(t)
    expect(lineOf(t, "ui")):eq("main ↑2 ↓1 clean")
    fake:of("ui")
    fake:changeFiles()
    for _, name in ipairs { "docs", "engine" } do calls(name) end
    t:waitUntil(function() return lineOf(t, "ui") == "main ↑2 ↓1 1 changed" end, 8000, "the change")
    -- The others weren't read again.
    for _, name in ipairs { "docs", "engine" } do
        fake:of(name)
        expect(table.concat(fake:calls(), "; ")):eq("")
    end
end)

test("the help has the list's keys, and F1 opens it here", function(t)
    start(t, 100, 40)
    press(t, "F1")
    expect(box()):eq("help")
    says(t, "All of them")
    says(t, "Pull every one whose branch only has to move forward")
    saysNot(t, "Stage or unstage")
    press(t, "Escape")
    expect(box()):eq("")
    press(t, "DownArrow", "Enter", "Shift+Slash")
    says(t, "Back to the list of repositories")
    says(t, "Stage or unstage")
end)

test("a narrow screen has every line in one piece", function(t)
    start(t, 60, 12)
    expect(lineOf(t, "engine")):eq("main ↑2 ↓1 8 changed, 1 conflict")
    for line in t:screen():gmatch("[^\n]+") do expect(utf8.len(line) <= 60, line):eq(true) end
    press(t, "DownArrow", "Enter")
    says(t, "F1  F2  F3  F4")
end)

test("P leaves out a branch to publish that has no commits of its own, and names it", function(t)
    fake:of("docs")
    fake:setRemotes({ "origin" }, false)
    fake:setApart(0, 0)
    fake:removeRef("origin/main")
    for _, name in ipairs { "engine", "ui" } do
        fake:of(name)
        fake:setApart(0, 1)
    end
    start(t)
    press(t, "F5")
    expect(lineOf(t, "docs")):eq("main new clean")
    ask(t, "Shift+P")
    says(t, "Nothing can be pushed")
    says(t, "docs: not pushed, main has no commits of its own")
    press(t, "Escape")
    fake:of("engine")
    fake:setApart(1, 1)
    calls("docs")
    calls("engine")
    ask(t, "Shift+P")
    says(t, "Push 1 repository?")
    says(t, "docs: not pushed, main has no commits of its own")
    press(t, "Enter")
    expect(calls("docs")):eq("pushPlan; refs")
    expect(calls("engine")):eq("pushPlan; push main origin/main")
end)

test("P leaves out a branch to publish that the remote has under its name already", function(t)
    fake:of("docs")
    fake:setRemotes({ "origin" }, false)
    fake:setApart(0, 0)
    for _, name in ipairs { "engine", "ui" } do
        fake:of(name)
        fake:setApart(0, 1)
    end
    start(t)
    ask(t, "Shift+P")
    says(t, "Nothing can be pushed")
    says(t, "docs: not pushed, origin/main has it already: publish it from the")
end)

test("a line says in a few words why one can't be read, also of a text that begins with a path", function(t)
    fake:of("docs")
    fake:fail("info", "E:\\work\\docs isn't in a git repository")
    fake:of("ui")
    fake:fail("info", "There is no folder E:\\work\\ui")
    fake:of("engine")
    fake:fail("info", "fatal: cannot change to 'E:\\work\\engine': Permission denied")
    start(t, 130)
    press(t, "F5")
    expect(lineOf(t, "docs")):eq("not a git repository")
    expect(lineOf(t, "ui")):eq("no such folder")
    expect(lineOf(t, "engine")):eq("cannot change to 'E:\\work\\engine'")
    says(t, "E:\\work\\docs isn't in a git repository") -- beside the list, in full
end)

-- The screen's line of the list that has `text`, with one space for many; nil for none.
local function lineWith(t, text)
    for each in t:screen("repos_list"):gmatch("[^\n]+") do
        local line = each:gsub("%s+", " ")
        if line:find(text, 1, true) then return line end
    end
    return nil
end

test("a long name gives way to the branch", function(t)
    for _, columns in ipairs { 60, 80, 110 } do
        start(t, columns)
        press(t, "p") -- and what came of it beside the branch
        local detached = lineWith(t, "detached at") or ""
        expect(detached, columns):contains("proto")
        expect(detached, columns):contains("\u{2026}") -- of the name
        expect(lineWith(t, "engine"), columns):contains("engine main 1 new commit")
        for line in t:screen():gmatch("[^\n]+") do expect(utf8.len(line) <= columns, line):eq(true) end
    end
end)

test("with the quiet ones hidden, the line stays on its repository while lines come back above it", function(t)
    fake:of("docs")
    fake:setApart(0, 0)
    start(t)
    press(t, "F5", "h", "End")
    expect(lineOf(t, "docs")):eq(nil)
    says(t, "\u{258C}ui")
    fake:of("docs")
    fake:fail("fetch", "fatal: unable to access 'https://example.com/docs.git/'")
    press(t, "f")
    expect(lineOf(t, "docs")):contains("unable to access")
    says(t, "\u{258C}ui")
    expect(list.current().name):eq("ui")
    press(t, "Enter")
    expect(repos.open):eq(5)
end)

test("with the quiet ones hidden, the line goes to the one before when its own goes", function(t)
    start(t)
    press(t, "h", "End")
    says(t, "\u{258C}ui")
    fake:of("ui")
    fake:setApart(0, 0)
    press(t, "F5")
    expect(lineOf(t, "ui")):eq(nil)
    says(t, "\u{258C}tools")
    expect(list.current().name):eq("tools")
end)

test("F5 while all of them are pulled reads them once that is through", function(t)
    start(t)
    fake:of("engine")
    fake:hold("fetch")
    t:press("p")
    t:waitUntil(function() return (lineOf(t, "engine") or ""):find("Pulling", 1, true) ~= nil end, 5000, "the pull")
    -- docs is pulled, and read again after that.
    local pulled = {}
    t:waitUntil(function()
        fake:of("docs")
        for _, call in ipairs(fake:calls()) do pulled[#pulled + 1] = call end
        return table.concat(pulled, "; "):find("integrate forward; info; status", 1, true) ~= nil
    end, 5000, "docs")
    t:press("F5")
    t:frames(5)
    fake:of("docs")
    expect(table.concat(fake:calls(), "; ")):eq("")
    fake:of("engine")
    fake:release()
    local later = ""
    t:waitUntil(function()
        fake:of("docs")
        later = later .. table.concat(fake:calls(), "; ")
        return later == "info; status"
    end, 5000, "the read after the pull")
end)

test("a worktree fetched after its repository has the same news", function(t)
    fake:of("docs")
    fake:share("ui")
    fake:setFetched(4, false)
    start(t)
    press(t, "f")
    expect(lineOf(t, "docs")):eq("main 3 new on origin/main ↑2 ↓4 clean")
    expect(lineOf(t, "ui")):eq("main 3 new on origin/main ↑2 ↓4 clean")
end)

test("a fetch says when the upstream is gone, and a pull goes on once it is there again", function(t)
    fake:of("ui")
    fake:setFetched(1, true)
    start(t)
    press(t, "f")
    expect(lineOf(t, "ui")):eq("main upstream gone gone clean")
    says(t, "1 with upstream gone")
    fake:of("ui")
    fake:setFetched(1, false)
    press(t, "p")
    expect(lineOf(t, "ui")):eq("main 1 new commit ↑2 clean")
end)

test("] and [ go over the hidden repositories too, as the header counts them", function(t)
    fake:of("docs")
    fake:setApart(0, 0)
    start(t)
    press(t, "F5", "h", "Enter")
    says(t, " engine  main")
    says(t, "2/5")
    press(t, "LeftBracket")
    expect(repos.open):eq(1)
    says(t, "1/5")
    press(t, "F1")
    says(t, "\u{258C}engine") -- docs is hidden: the next one
end)

test("P leaves out a branch that is gone on the remote", function(t)
    fake:of("ui")
    fake:setGone()
    start(t, 130)
    press(t, "F5")
    expect(lineOf(t, "ui")):eq("main gone clean")
    calls("ui")
    ask(t, "Shift+P")
    says(t, "Push 2 repositories?")
    says(t, "ui: not pushed, origin/main is gone: push it from the repository")
    press(t, "Enter")
    expect(calls("ui")):eq("pushPlan")
end)

test("a line says when its branch isn't on the remote yet, and how many stashes it has", function(t)
    fake:of("docs")
    fake:setRemotes({ "origin" }, false)
    fake:of("ui")
    fake:addStashes(2)
    fake:of("engine")
    fake:addStashes(1)
    start(t)
    press(t, "F5")
    expect(lineOf(t, "docs")):eq("main new clean")
    expect(lineOf(t, "ui")):eq("main ↑2 ↓1 clean, 2 stashed")
    expect(lineOf(t, "engine")):eq("main ↑2 ↓1 8 changed, 1 conflict") -- no room for them
    -- Nothing is to be pulled into it, which isn't counted.
    press(t, "p")
    expect(lineOf(t, "docs")):eq("main not published new clean")
    says(t, "Pulled: 2 moved forward, 1 failed")
end)

test("the files beside the list are others when the same number of other files changed", function(t)
    fake:of("ui")
    fake:setFiles({ { path = "first.txt", oldPath = "", unstaged = "modified" } }, {})
    start(t, 130)
    press(t, "F5", "End")
    says(t, "M first.txt")
    fake:of("ui")
    fake:setFiles({ { path = "second.txt", oldPath = "", unstaged = "modified" } }, {})
    t:press("F5")
    t:waitUntil(function() return t:screen():find("second.txt", 1, true) ~= nil end, 5000, "the other file")
    saysNot(t, "first.txt")
    saysNot(t, "Read again")
end)

test("only one thing is done to all of them at a time, and it is said at once", function(t)
    start(t)
    fake:of("engine")
    fake:hold("fetch")
    list.fetch()
    expect(repos.doing):eq("Fetching")
    local ok, problem = pcall(function() return repos:pullAll() end)
    expect(ok):eq(false)
    expect(tostring(problem)):contains("Fetching: wait for it")
    fake:of("engine")
    fake:release()
    settle(t)
    expect(repos.doing):eq("")
end)

test("what is cancelled before it began ends all the same", function(t)
    start(t)
    repos:fetchAll():cancel()
    t:waitUntil(function() return repos.doing == "" end, 5000, "the end")
    press(t, "p")
    says(t, "Pulled:")
end)

test("a repository and its worktree are never at work at once", function(t)
    start(t)
    for _, name in ipairs { "docs", "engine", "ui" } do calls(name) end
    fake:of("docs")
    fake:hold("fetch")
    t:press("f")
    t:waitUntil(function() return (lineOf(t, "engine") or ""):find("nothing new", 1, true) ~= nil end, 5000,
        "the others")
    t:frames(5)
    expect(calls("ui")):eq("")
    fake:of("docs")
    fake:release()
    settle(t)
    expect(calls("ui")):eq("fetch all")
    expect(lineOf(t, "ui")):contains("nothing new")
end)

test("after Esc the line says it stops until git has ended", function(t)
    start(t)
    fake:of("engine")
    fake:holdThroughStop("fetch")
    t:press("p")
    t:waitUntil(function() return (lineOf(t, "engine") or ""):find("Pulling", 1, true) ~= nil end, 5000, "the pull")
    t:press("Escape")
    t:frames(3)
    says(t, " Stopping... ")
    saysNot(t, "Esc stop")
    saysNot(t, "pull all")
    fake:of("engine")
    fake:release()
    settle(t)
    saysNot(t, "Stopping")
    says(t, "pull all")
    expect(lineOf(t, "engine")):contains("stopped")
end)

test("a look at what has changed asks git no more than it needs", function(t)
    for _, name in ipairs { "docs", "engine", "protocol", "tools", "ui" } do
        fake:of(name)
        fake:watch()
    end
    start(t)
    fake:of("tools")
    fake:calls()
    fake:signsAsked()
    fake:of("ui")
    fake:signsAsked()
    fake:changeFiles()
    t:waitUntil(function() return lineOf(t, "ui") == "main ↑2 ↓1 1 changed" end, 8000, "the change")
    expect(fake:signsAsked()):eq(1) -- not again for the read
    -- One that can't be read isn't read again while git says the same of it.
    fake:of("tools")
    expect(table.concat(fake:calls(), "; ")):eq("")
    expect(fake:signsAsked()):eq(1)
end)

test("F5 while they are read reads them again after that, not beside it", function(t)
    start(t)
    fake:of("docs")
    fake:hold("status")
    fake:calls()
    t:press("F5")
    t:frames(3)
    t:press("F5")
    t:frames(5)
    fake:of("docs")
    expect(table.concat(fake:calls(), "; ")):eq("info; status")
    fake:release()
    local later = ""
    t:waitUntil(function()
        fake:of("docs")
        later = later .. table.concat(fake:calls(), "; ")
        return later == "info; status"
    end, 5000, "the second read")
end)

test("] and [ open the next repository and the one before, in the same view", function(t)
    start(t)
    press(t, "Enter", "F4")
    says(t, " docs  main")
    says(t, "1/5")
    press(t, "RightBracket")
    says(t, " engine  main")
    says(t, "2/5")
    expect(require("lib.app").state.view):eq("branches")
    press(t, "LeftBracket")
    expect(repos.open):eq(1)
    press(t, "LeftBracket")
    says(t, "This is the first repository")
    expect(repos.open):eq(1)
    press(t, "RightBracket", "F1")
    says(t, "\u{258C}engine")
end)

test("h hides the repositories with nothing to do, and shows them again", function(t)
    fake:of("docs")
    fake:setApart(0, 0)
    start(t)
    press(t, "F5")
    expect(lineOf(t, "docs")):eq("main clean")
    press(t, "End", "h")
    says(t, " work  5 repositories, 1 hidden")
    expect(lineOf(t, "docs")):eq(nil)
    says(t, "\u{258C}ui")
    press(t, "Home", "Enter")
    expect(repos.open):eq(2)
    press(t, "F1")
    says(t, "\u{258C}engine")
    press(t, "h")
    says(t, "\u{258C}engine")
    expect(lineOf(t, "docs")):eq("main clean")
end)
