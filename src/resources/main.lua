-- A git repository in the terminal: its commits, its work tree, its branches. The `git` global is the C++ side
-- (src/git/viewer.cppm). lib/app.lua has what shows, lib/loader.lua asks git for it, lib/work.lua changes the repository.
ui.app { org = "imlui", app = "imlui-git" } -- the storage folder: before lib/look.lua reads it

local app = require "lib.app"
local keys = require "lib.keys"
local loader = require "lib.loader"
local look = require "lib.look"
local actions = require "lib.actions"
local commit = require "lib.commit"
local repo = require "lib.repo"
local watching = require "lib.watching"

keys.bind()
watching.start()

local shown = ""
onFrame(function() -- after the keys: what they changed is asked for at once
    commit.fit()
    loader.updateAll()
    local now = app.state.view .. ("%d %d"):format(windowSize())
    if now ~= shown then
        shown = now
        actions.cursor().reveal()
    end
end)

local function view(name)
    local parts = require("views." .. name)
    local children = {}
    for i, part in ipairs(parts) do
        if i > 1 then
            local left = app.PARTS[name][i - 1]
            children[#children + 1] = Divider { vertical = true, height = "fill", visible = function()
                return select(2, look.shows(name, left))
            end }
        end
        children[#children + 1] = part
    end
    return Row { spacing = 8, height = "fill", align = "top", table.unpack(children) }
end
local views = { commits = view "commits", changes = view "changes", branches = view "branches" }

local function gap() return Spacer { height = 16, visible = look.roomy } end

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
        require "views.header",
        gap(),
        Loader { item = function() return views[app.state.view] end },
        gap(),
        require "views.hints",
    },
    require "views.commit_box",
    require "views.branch_box",
    require "views.stash_box",
    require "views.question_box",
    require "views.problem_box",
    require "views.help_box",
}
