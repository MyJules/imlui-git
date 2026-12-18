-- What shows: the list of a folder's repositories, or one repository. The screen is built anew for each, from modules
-- that are loaded anew, so that nothing of the repository before stays: no selection, no text, no answer of git's.
local s = state { serial = 0 }
local M = { state = s }

--- Whether the app shows a folder of repositories, and not one alone.
M.many = repos.many

--- The view a repository opens with, nil for the commits.
M.view = nil

-- These go on while the screens change.
local KEPT = { ["lib.session"] = true, ["lib.repos"] = true }

local closers = {}

--- `stop()` is called when what shows now goes: for what would go on without its elements, as a watcher or a timer.
--- Returns `stop`.
function M.whileOpen(stop)
    closers[#closers + 1] = stop
    return stop
end

local function forget()
    for _, stop in ipairs(closers) do stop() end
    closers, M.tree = {}, nil
    for name in pairs(package.loaded) do
        if (name:find "^lib%." or name:find "^views%.") and not KEPT[name] then package.loaded[name] = nil end
    end
    for id in pairs(ui.ids) do ui.ids[id] = nil end -- the new elements have the same ones
end

local function build()
    M.tree = require(M.isInRepository() and "views.repository" or "views.repositories")
    s.serial = s.serial + 1
end

--- Whether one repository shows, and not their list.
function M.isInRepository() return not M.many or repos.open > 0 end

--- The screen, for a Loader: another one after show().
function M.screen()
    local _ = s.serial
    return M.tree
end

--- Shows the repository at `index` of the list, in its view `view`; without `index` the list.
function M.show(index, view)
    forget()
    M.view = view
    if index then repos:enter(index) else repos:leave() end
    s.serial = s.serial + 1
    setTimeout(build, 0) -- once the key that asked for it is done with
end

--- The first screen.
function M.start() build() end

return M
