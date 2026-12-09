-- SPDX-License-Identifier: AGPL-3.0-or-later
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local w = math.max(1, ctx.max_x - origin_x)
    local h = math.max(1, ctx.max_y - origin_y)
    local pitch = ctx.params.pitch
    local clockwise = ctx.params.clockwise
    assert(pitch >= 0.75 and pitch <= 2, "Spiral pitch is outside its schema")
    assert(4 * math.ceil(math.min(w, h) / (2 * pitch)) + 6 <= 100000,
           "Spiral exceeds 100000 points")
    local last_x, last_y
    local function point(x, y)
        if clockwise then x = w - x end
        if x ~= last_x or y ~= last_y then
            out:point(origin_x + x, origin_y + y)
            last_x, last_y = x, y
        end
    end
    local left, bottom, right, top = 0, 0, w, h
    point(left, bottom)
    while left <= right and bottom <= top do
        point(right, bottom)
        -- A collapsed final strip needs one traversal, not a return over it.
        if bottom == top then break end
        point(right, top)
        if left == right then break end
        point(left, top)
        bottom = bottom + pitch
        if bottom > top then break end
        point(left, bottom)
        left, right, top = left + pitch, right - pitch, top - pitch
    end
end
