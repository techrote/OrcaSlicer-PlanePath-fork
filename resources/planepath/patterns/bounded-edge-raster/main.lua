-- SPDX-License-Identifier: AGPL-3.0-or-later
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local w = math.max(1, ctx.max_x - origin_x)
    local h = math.max(1, ctx.max_y - origin_y)
    local axis, bias = ctx.params.axis, ctx.params.bias
    assert(math.abs(bias) <= 0.6, "Bias must preserve monotone row ordering")
    local swap = axis == "y" or (axis == "auto" and h > w)
    if swap then w, h = h, w end

    -- The row map derivative has maximum 1 + abs(bias). With this
    -- many rows, the mean-value theorem bounds every transverse gap
    -- by one grid unit. No adaptive reduction when a quota is exceeded.
    local rows = math.ceil(h * (1 + math.abs(bias)))
    assert(2 * (rows + 1) <= 100000, "Bounded edge raster exceeds 100000 points")
    local function point(x, y)
        if swap then out:point(origin_x + y, origin_y + x)
        else out:point(origin_x + x, origin_y + y) end
    end
    for row = 0, rows do
        local t = row / rows
        local y = h * (t + bias * math.sin(2 * math.pi * t) / (2 * math.pi))
        if row == 0 then y = 0 elseif row == rows then y = h end
        if row % 2 == 0 then point(0, y) point(w, y)
        else point(w, y) point(0, y) end
    end
end
