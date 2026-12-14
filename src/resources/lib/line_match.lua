-- Finds the lines of a diff in a newer reading of it: the file, or what is staged of it, may have changed between.
local FAR = 20 -- lines: the same text that is further away is more likely another line

local function isSame(a, b) return a.kind == b.kind and a.text == b.text end

-- How far apart two lines are on the side that both are on, else on no side: huge.
local function distance(a, b)
    local old = a.oldLine and b.oldLine and math.abs(a.oldLine - b.oldLine) or math.huge
    local new = a.newLine and b.newLine and math.abs(a.newLine - b.newLine) or math.huge
    return math.min(old, new) -- one side of the two seldom changes
end

-- How many lines are the same from the start on.
local function sameStart(old, new)
    local n = 0
    while n < #old and n < #new and isSame(old[n + 1], new[n + 1])
        and old[n + 1].oldLine == new[n + 1].oldLine and old[n + 1].newLine == new[n + 1].newLine do
        n = n + 1
    end
    return n
end

-- How many lines up from the end are the same, `most` at most. All of them have to have moved alike, and on one side
-- only: else they are another part that happens to say the same.
local function sameEnd(old, new, most)
    local n, movedOld, movedNew = 0, nil, nil
    while n < most do
        local a, b = old[#old - n], new[#new - n]
        if not isSame(a, b) then break end
        if a.oldLine and b.oldLine then
            movedOld = movedOld or b.oldLine - a.oldLine
            if b.oldLine - a.oldLine ~= movedOld then break end
        end
        if a.newLine and b.newLine then
            movedNew = movedNew or b.newLine - a.newLine
            if b.newLine - a.newLine ~= movedNew then break end
        end
        if (movedOld or 0) ~= 0 and (movedNew or 0) ~= 0 then break end
        n = n + 1
    end
    return n
end

--- A function from a line's place in `old` to the one in `new`, or to that of the nearest line when it is gone; and
--- whether the two are the same.
return function(old, new)
    local start = sameStart(old, new)
    local ending = sameEnd(old, new, math.min(#old, #new) - start)
    return function(index)
        if index <= start then return index end
        if index > #old - ending then return index + #new - #old end
        local line, best, least = old[index], start + 1, math.huge
        for i = start + 1, #new - ending do
            local apart = distance(line, new[i])
            if line.text ~= new[i].text then
                apart = apart + FAR
            elseif line.kind ~= new[i].kind then
                apart = apart + 0.5 -- only decides between two that are as near
            end
            if apart < least then best, least = i, apart end
        end
        return math.max(1, math.min(#new, best))
    end, start == #old and start == #new
end
