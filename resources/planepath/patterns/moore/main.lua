-- SPDX-License-Identifier: AGPL-3.0-or-later
-- Original four-quadrant Moore construction using signed-axis Hilbert blocks.
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local side = 2
    local extent = math.max(ctx.max_x - origin_x + 1, ctx.max_y - origin_y + 1)
    while side < extent do side = side * 2 end
    assert(side * side + 1 <= 100000, "Moore covering square exceeds 100000 points")
    local rotation = ctx.params.rotation
    local function point(x, y)
        for turn = 1, rotation do x, y = side - 1 - y, x end
        out:point(origin_x + x, origin_y + y)
    end
    local function visit(n, x, y, ax, ay, bx, by)
        if n == 1 then point(x, y) return end
        local h = n / 2
        visit(h, x, y, bx, by, ax, ay)
        visit(h, x + h * ax, y + h * ay, ax, ay, bx, by)
        visit(h, x + h * (ax + bx), y + h * (ay + by), ax, ay, bx, by)
        visit(h, x + (h - 1) * ax + (n - 1) * bx,
                 y + (h - 1) * ay + (n - 1) * by, -bx, -by, -ax, -ay)
    end
    local h = side / 2
    visit(h, h - 1, 0, -1, 0, 0, 1)
    visit(h, h - 1, h, -1, 0, 0, 1)
    visit(h, h, side - 1, 1, 0, 0, -1)
    visit(h, h, h - 1, 1, 0, 0, -1)
    point(h - 1, 0)
end
