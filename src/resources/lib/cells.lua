-- Text in a terminal's columns: some characters take two.
local M = {}

local CHARACTER = "[\0-\x7F\xC2-\xFD][\x80-\xBF]*"
local TAB = 4
local LONGEST = 4000 -- bytes of a line worth showing: a minified file is one line

local widths = {}
local function widthOf(character)
    local width = widths[character]
    if not width then
        width = #character == 1 and 1 or textSize(character) // 8
        widths[character] = width
    end
    return width
end

--- How many columns `text` takes.
function M.width(text)
    if not text:find("[\x80-\xFF]") then return #text end
    local width = 0
    for character in text:gmatch(CHARACTER) do width = width + widthOf(character) end
    return width
end

--- A file's line as it can be shown: tabs as spaces, nothing that isn't a character.
function M.clean(text)
    if #text > LONGEST then text = text:sub(1, LONGEST):gsub("[\xC2-\xFD][\x80-\xBF]*$", "") end
    if not utf8.len(text) then text = text:gsub("[\x80-\xFF]", "\u{FFFD}") end
    text = text:gsub("\r$", "")
    if not text:find("%c") then return text end
    local out, column = {}, 0
    for character in text:gmatch(CHARACTER) do
        local shown = character
        if character == "\t" then
            shown = (" "):rep(TAB - column % TAB)
        elseif character:find("%c") then
            shown = "\u{FFFD}"
        end
        out[#out + 1] = shown
        column = column + (character == "\t" and #shown or widthOf(shown))
    end
    return table.concat(out)
end

--- `text` without its first `columns` columns.
function M.from(text, columns)
    if columns <= 0 then return text end
    if not text:find("[\x80-\xFF]") then return text:sub(columns + 1) end
    local at, column = 1, 0
    for character in text:gmatch(CHARACTER) do
        if column >= columns then break end
        at, column = at + #character, column + widthOf(character)
    end
    return (" "):rep(column - columns) .. text:sub(at) -- half of a wide one
end

--- `text`, or the start of it and an ellipsis.
function M.firstPart(text, columns)
    if M.width(text) <= columns then return text end
    local out, width = {}, 1
    for character in text:gmatch(CHARACTER) do
        width = width + widthOf(character)
        if width > columns then break end
        out[#out + 1] = character
    end
    return table.concat(out) .. "\u{2026}"
end

--- `text`, or an ellipsis and the end of it: of a path, the name says most.
function M.lastPart(text, columns)
    local width = M.width(text)
    if width <= columns then return text end
    return "\u{2026}" .. M.from(text, width - columns + 1)
end

return M
