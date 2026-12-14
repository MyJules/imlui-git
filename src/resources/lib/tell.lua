-- Messages that take longer to read than a word that something is done, for which snackbar() is enough.
local problem = require "lib.problem"

local M = {}

--- Why something isn't done.
function M.why(text) snackbar(text, { duration = 8000 }) end

--- What is needed for a while: it is read while it is done.
function M.long(text) snackbar(text, { duration = 12000 }) end

--- For what is called with git's message: shows it in a box with this title.
function M.failure(title) return function(text) problem.show(title, text) end end

return M
