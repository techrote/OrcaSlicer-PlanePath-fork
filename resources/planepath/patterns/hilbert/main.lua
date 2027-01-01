-- SPDX-License-Identifier: AGPL-3.0-or-later
-- Recursive Hilbert traversal, independently written for PlanePath.
-- The initial axes alternate with covering order to match the infinite-Hilbert
-- convention in Orca's FillPlanePath.cpp, whose native implementation credits
-- Math::PlanePath (Kevin Ryde). Native raw coordinates are the parity oracle.
function generate(ctx, out)
    local extent = math.max(ctx.max_x - ctx.min_x + 1,
                            ctx.max_y - ctx.min_y + 1)
    local side, order = 2, 1
    while side < extent do
        side = side * 2
        order = order + 1
    end
    assert(side * side <= 100000, "Hilbert covering square exceeds 100000 points")

    -- Each sub-square has a lattice origin and two signed axes.
    -- Its endpoints are origin and origin + (n - 1) * the second axis.
    local function visit(n, x, y, ax, ay, bx, by)
        if n == 1 then
            out:point(x, y)
            return
        end
        local h = n / 2
        visit(h, x, y, bx, by, ax, ay)
        visit(h, x + h * ax, y + h * ay, ax, ay, bx, by)
        visit(h, x + h * (ax + bx), y + h * (ay + by), ax, ay, bx, by)
        visit(h, x + (h - 1) * ax + (n - 1) * bx,
                 y + (h - 1) * ay + (n - 1) * by, -bx, -by, -ax, -ay)
    end
    if order % 2 == 0 then
        visit(side, ctx.min_x, ctx.min_y, 1, 0, 0, 1)
    else
        visit(side, ctx.min_x, ctx.min_y, 0, 1, 1, 0)
    end
end
