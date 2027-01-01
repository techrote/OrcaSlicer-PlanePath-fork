-- SPDX-License-Identifier: AGPL-3.0-or-later
-- Original recursive construction: each 3x3 child traversal reflects x on
-- odd child rows and y on odd child columns. Entries/exits meet by unit steps.
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local side = 3
    local extent = math.max(ctx.max_x - origin_x + 1, ctx.max_y - origin_y + 1)
    while side < extent do side = side * 3 end
    assert(side * side <= 100000, "Peano covering square exceeds 100000 points")
    local transpose = ctx.params.transpose
    local function visit(n, x, y, dx, dy)
        if n == 1 then
            if transpose then out:point(origin_x + y, origin_y + x)
            else out:point(origin_x + x, origin_y + y) end
            return
        end
        local h = n / 3
        for col = 0, 2 do
            for step = 0, 2 do
                local row = col % 2 == 0 and step or 2 - step
                local fx, fy = row % 2 == 1, col % 2 == 1
                visit(h, x + (col * h + (fx and h - 1 or 0)) * dx,
                         y + (row * h + (fy and h - 1 or 0)) * dy,
                         fx and -dx or dx, fy and -dy or dy)
            end
        end
    end
    visit(side, 0, 0, 1, 1)
end
