-- SPDX-License-Identifier: AGPL-3.0-or-later
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local w = math.max(1, ctx.max_x - origin_x)
    local h = math.max(1, ctx.max_y - origin_y)
    local rows = math.ceil(h)
    local bias = ctx.params.bias
    assert(math.abs(bias) <= 0.6, "Edge bias must preserve monotone row ordering")
    assert(2 * (rows + 1) <= 100000, "Edge-biased raster exceeds 100000 points")
    for row = 0, rows do
        local t = row / rows
        local y = h * (t + bias * math.sin(2 * math.pi * t) / (2 * math.pi))
        if row % 2 == 0 then
            out:point(origin_x, origin_y + y)
            out:point(origin_x + w, origin_y + y)
        else
            out:point(origin_x + w, origin_y + y)
            out:point(origin_x, origin_y + y)
        end
    end
end
