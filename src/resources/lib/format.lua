-- Text for times and counts.
local M = {}

local DAY = 86400 -- seconds
local STEPS = { { 365 * DAY, "y" }, { 30 * DAY, "mo" }, { 7 * DAY, "w" }, { DAY, "d" }, { 3600, "h" }, { 60, "m" } }

--- How long ago a Unix time was: "5m ago".
function M.ago(time)
    local seconds = os.time() - time
    for _, step in ipairs(STEPS) do
        if seconds >= step[1] then return ("%d%s ago"):format(seconds // step[1], step[2]) end
    end
    return "now"
end

function M.date(time)
    local known, date = pcall(os.date, "%Y-%m-%d %H:%M", time) -- a commit may have a year the system has no date for
    return (known and date or "@" .. time) .. ", " .. M.ago(time)
end

--- A count with its noun: "1 file", "12 files".
function M.count(n, noun) return ("%d %s%s"):format(n, noun, n == 1 and "" or "s") end

--- How far a branch and its upstream are apart: "↑2 ↓1", "" for not at all; "gone" when the upstream isn't there.
function M.apart(ref)
    if ref.upstreamGone then return "gone" end
    local out = {}
    if ref.ahead > 0 then out[1] = "\u{2191}" .. ref.ahead end
    if ref.behind > 0 then out[#out + 1] = "\u{2193}" .. ref.behind end
    return table.concat(out, " ")
end

return M
