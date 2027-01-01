-- SPDX-License-Identifier: AGPL-3.0-or-later
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local w = math.max(1, ctx.max_x - origin_x)
    local h = math.max(1, ctx.max_y - origin_y)
    local rows = math.ceil(h)
    local spread = ctx.params.spread
    if ctx.params.alternate_layers and ctx.layer_index % 2 == 1 then spread = -spread end
    assert(2 * (rows + 1) <= 100000, "Fan meander exceeds 100000 points")
    for row = 0, rows do
        local t = row / rows
        local shift = h * spread * t * (1 - t)
        local left, right = h * t - shift, h * t + shift
        if row % 2 == 0 then
            out:point(origin_x, origin_y + left)
            out:point(origin_x + w, origin_y + right)
        else
            out:point(origin_x + w, origin_y + right)
            out:point(origin_x, origin_y + left)
        end
    end
end
