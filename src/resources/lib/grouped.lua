-- Items in groups, as the rows of a list: { header, count } before each group that has some, and an empty line between
-- two groups.

--- groups: { title, has(item) }s; rowOf(item, group): an item's row.
return function(items, groups, rowOf)
    local rows = {}
    for _, group in ipairs(groups) do
        local header
        for _, item in ipairs(items) do
            if group.has(item) then
                if not header then
                    if #rows > 0 then rows[#rows + 1] = { header = "", count = 0 } end
                    header = { header = group.title, count = 0, alarming = group.alarming }
                    rows[#rows + 1] = header
                end
                header.count = header.count + 1
                rows[#rows + 1] = rowOf(item, group)
            end
        end
    end
    return rows
end
