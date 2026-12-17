-- A git repository in the terminal: its commits, its work tree, its branches. The `git` global is the C++ side
-- (src/git/viewer.cppm). lib/app.lua has what shows, lib/loader.lua asks git for it, lib/work.lua changes the
-- repository.
ui.app { org = "imlui", app = "imlui-git" } -- the storage folder: before lib/look.lua reads it

local app = require "lib.app"
local loader = require "lib.loader"
local look = require "lib.look"
local actions = require "lib.actions"
local commit = require "lib.commit"
local repo = require "lib.repo"
local watching = require "lib.watching"

local branch_box = require "views.branch_box"
local branches_view = require "views.branches"
local changes_view = require "views.changes"
local commit_box = require "views.commit_box"
local commits_view = require "views.commits"
local header = require "views.header"
local help_box = require "views.help_box"
local hints = require "views.hints"
local keys = require "views.keys"
local problem_box = require "views.problem_box"
local question_box = require "views.question_box"
local stash_box = require "views.stash_box"

watching.start()

local shown = ""
onFrame(function() -- after the keys: what they changed is asked for at once
    commit.fit()
    loader.updateAll()
    local now = app.state.view .. ("%d %d"):format(window.width, window.height)
    if now ~= shown then
        shown = now
        actions.cursor().reveal()
    end
end)

-- The view `name`: its parts beside each other, with a line between two that show.
local function view(name, parts)
    local children = {}
    for i, part in ipairs(parts) do
        if i > 1 then
            local left = app.PARTS[name][i - 1]
            children[#children + 1] = Divider { orientation = "vertical", height = "fill", visible = function()
                return select(2, look.shows(name, left))
            end }
        end
        children[#children + 1] = part
    end
    return Row { spacing = look.COLUMN, height = "fill", align = "start", table.unpack(children) }
end
local views = {
    commits = view("commits", commits_view),
    changes = view("changes", changes_view),
    branches = view("branches", branches_view),
}

local function gap() return Spacer { height = look.ROW, visible = look.roomy } end

return ApplicationWindow {
    title = function()
        local info = repo.info.value
        return info and ("%s: %s"):format(info.name, repo.head()) or "git"
    end,
    padding = 0, spacing = 0, scrollable = false,
    Column {
        height = "fill", spacing = 0,
        -- A press that nothing takes takes the keys from the search field.
        onPressedChanged = function(_, pressed) if pressed then app.state.searching = false end end,
        keys,
        header,
        gap(),
        Loader { item = function() return views[app.state.view] end },
        gap(),
        hints,
    },
    commit_box,
    branch_box,
    stash_box,
    question_box,
    problem_box,
    help_box,
}
