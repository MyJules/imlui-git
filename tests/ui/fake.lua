---@meta
-- For the Lua language server, which can't know the globals that C++ makes. No test loads this file.

--- The made-up repository. Fake::declare in made_up.cppm says what its functions do.
---@type table<string, function>
fake = {}
