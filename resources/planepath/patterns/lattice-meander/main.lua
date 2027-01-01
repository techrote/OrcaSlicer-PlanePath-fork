-- SPDX-License-Identifier: AGPL-3.0-or-later
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local w = math.max(1, ctx.max_x - origin_x)
    local h = math.max(1, ctx.max_y - origin_y)
    local axis = ctx.params.axis
    local swap = axis == "y" or (axis == "auto" and h > w)
    if swap then w, h = h, w end
    local nx, ny = math.ceil(w) + 1, math.ceil(h) + 1
    if nx % 2 == 0 then nx = nx + 1 end
    if ny % 2 == 1 then ny = ny + 1 end
    assert(nx * ny <= 100000, "Lattice meander exceeds 100000 points")
    local function point(x, y)
        if swap then out:point(origin_x + y, origin_y + x)
        else out:point(origin_x + x, origin_y + y) end
    end
    for band = 0, ny / 2 - 1 do
        local y = 2 * band
        for step = 0, nx - 1 do
            local x = band % 2 == 0 and step or nx - 1 - step
            if step % 2 == 0 then point(x, y) point(x, y + 1)
            else point(x, y + 1) point(x, y) end
        end
    end
end
