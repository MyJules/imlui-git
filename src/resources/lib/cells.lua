-- Text in a terminal's columns: some characters take two.
local look = require "lib.look"

local M = {}

local CHARACTER = "[\0-\x7F\xC2-\xFD][\x80-\xBF]*"
M.TAB = 4

local widths = {}
local function widthOf(character)
    local width = widths[character]
    if not width then
        width = #character == 1 and 1 or textSize(character) // look.COLUMN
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

local C1 = "\xC2[\x80-\x9F]" -- the control characters U+0080 to U+009F, which %c doesn't know

--- A line as it can be shown: tabs as spaces, control characters as a sign for one.
function M.clean(text)
    if not text:find("%c") and not text:find(C1) then return text end
    local out, column = {}, 0
    for character in text:gmatch(CHARACTER) do
        local shown = character
        if character == "\t" then
            shown = (" "):rep(M.TAB - column % M.TAB)
        elseif character:find("%c") or character:find("^" .. C1 .. "$") then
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

-- How many bytes of `text` fit in `columns`.
local function fitting(text, columns)
    if not text:sub(1, columns):find("[\x80-\xFF]") then return math.min(#text, columns) end
    local bytes, width = 0, 0
    for character in text:gmatch(CHARACTER) do
        width = width + widthOf(character)
        if width > columns then break end
        bytes = bytes + #character
    end
    return bytes
end

--- `text`, or the start of it and an ellipsis.
function M.firstPart(text, columns)
    if M.width(text) <= columns then return text end
    return text:sub(1, fitting(text, columns - 1)) .. "\u{2026}"
end

--- `text` as lines of at most `columns`, broken between words where that is possible. `hang`: spaces that the lines
--- after the first start with.
function M.wrap(text, columns, hang)
    columns = math.max(2, columns) -- a wide character
    if not hang or #hang > columns // 2 or columns - #hang < 2 then hang = "" end
    local lines = {}
    while true do
        local bytes = fitting(text, columns)
        if bytes == #text then break end
        local line, after = text:sub(1, bytes), text:match("^" .. CHARACTER, bytes + 1)
        if after ~= " " and widthOf(after) < 2 then line = line:match("^(.*%S)%s") or line end
        lines[#lines + 1] = line
        text = hang .. text:sub(#line + 1):gsub("^%s+", "")
    end
    lines[#lines + 1] = text
    return lines
end

--- `text`, or an ellipsis and the end of it: of a path, the name says most.
function M.lastPart(text, columns)
    local width = M.width(text)
    if width <= columns then return text end
    return "\u{2026}" .. M.from(text, width - columns + 1)
end

return M
