-- A commit's message in lines that fit. Its author broke it at some 72 columns: where that is too wide, the lines of a
-- paragraph or a list item are joined before they are wrapped again, or each one would leave a stub behind.
local cells = require "lib.cells"

-- A list item's mark with the spaces around it, nil for another line.
local function markOf(line)
    return line:match("^ *[-*+] +") or line:match("^ *\u{2022} +") or line:match("^ *%d+[.)] +")
end

-- A quote, a table, a heading, a rule, `Signed-off-by: ...`.
local function standsAlone(line)
    return line:find("^ *[>|#]") or line:find("^%p+$") or line:find("^%a+%-[%a-]+: ")
end

-- The first line of the trailers at the end (`Fixes: #12`), past the end without any.
local function trailersOf(lines)
    local first = #lines + 1
    while first > 1 and lines[first - 1]:find("^%a[%w-]*: ") do first = first - 1 end
    return (first == 1 or lines[first - 1] == "") and first or #lines + 1
end

--- The lines of `text` for a pane `columns` wide.
return function(text, columns)
    local lines, out = {}, {}
    for line in (text .. "\n"):gmatch("(.-)\n") do lines[#lines + 1] = cells.clean(line) end
    local trailers = trailersOf(lines)

    -- The lines that belong together, and the spaces that line them up after the first; isItem: of a list.
    local block, hang, isItem = {}, "", false
    local function flush()
        local tooWide = false
        for _, line in ipairs(block) do tooWide = tooWide or cells.width(line) > columns end
        if tooWide then
            for i = 2, #block do block[i] = block[i]:match("^ *(.*)") end
            block = cells.wrap(table.concat(block, " "), columns, hang)
        end
        table.move(block, 1, #block, #out + 1, out)
        block = {}
    end

    local fence -- of the code it is in
    for i, line in ipairs(lines) do
        local indent = #line:match("^ *")
        local isFence = line:match("^ *(```)") or line:match("^ *(~~~)")
        local mark = not fence and markOf(line)
        local isCode = fence or isFence or not mark and indent >= 4 and not (#block > 0 and isItem and indent <= #hang)
        local alone = isCode or line == "" or i >= trailers or not mark and standsAlone(line)
        local goesOn = #block > 0 and not alone and not mark and (indent == #hang or isItem and indent < #hang)
        if not goesOn then
            flush()
            isItem, hang = mark and true or false, (" "):rep(mark and cells.width(mark) or indent)
        end
        block[#block + 1] = line
        if alone then flush() end
        if isFence then fence = not fence and isFence or fence ~= isFence and fence or nil end
    end
    flush()
    return out
end
