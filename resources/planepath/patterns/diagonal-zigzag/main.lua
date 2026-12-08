-- SPDX-License-Identifier: AGPL-3.0-or-later
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local w = math.max(1, ctx.max_x - origin_x)
    local h = math.max(1, ctx.max_y - origin_y)
    local count = math.ceil((w + h) / math.sqrt(2))
    assert(2 * (count + 1) <= 100000, "Diagonal zigzag exceeds 100000 points")
    local mirror = ctx.params.mirror
    if ctx.params.alternate_layers and ctx.layer_index % 2 == 1 then mirror = not mirror end
    local last_x, last_y
    local function point(x, y)
        if mirror then y = h - y end
        if x ~= last_x or y ~= last_y then
            out:point(origin_x + x, origin_y + y)
            last_x, last_y = x, y
        end
    end
    for line = 0, count do
        local d = (w + h) * line / count
        local ax, ay = math.max(0, d - h), math.min(h, d)
        local bx, by = math.min(w, d), math.max(0, d - w)
        if line % 2 == 0 then point(ax, ay) point(bx, by)
        else point(bx, by) point(ax, ay) end
    end
end
