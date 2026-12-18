-- A git repository in the terminal: its commits, its work tree, its branches; or, in a folder that holds several, their
-- list first (views/repositories.lua). The `git` global is the C++ side (src/git/viewer.cppm). lib/session.lua has
-- which of the two shows; of a repository (views/repository.lua) lib/app.lua has what shows, lib/loader.lua asks git
-- for it, lib/work.lua changes it.
ui.app { org = "imlui", app = "imlui-git" } -- the storage folder: before lib/look.lua reads it

local session = require "lib.session"

session.start()

return ApplicationWindow {
    title = function()
        if not session.isInRepository() then return repos.folder end
        local repo = require "lib.repo" -- the one of the repository that shows now
        local info = repo.info.value
        return info and ("%s: %s"):format(info.name, repo.head()) or "git"
    end,
    padding = 0, spacing = 0, scrollable = false,
    Loader { item = session.screen },
}
