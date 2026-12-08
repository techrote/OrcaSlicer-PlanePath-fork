-- SPDX-License-Identifier: AGPL-3.0-or-later
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local w = math.max(1, ctx.max_x - origin_x)
    local h = math.max(1, ctx.max_y - origin_y)
    local a, k = ctx.params.amplitude, 2 * math.pi / ctx.params.wavelength
    local base = ctx.params.phase + ctx.layer_index * ctx.params.layer_shift
    local steps = math.max(1, math.ceil(w * math.sqrt(a * k * k / (8 * ctx.resolution))))
    local rows = math.ceil(h)
    assert((rows + 1) * (steps + 1) <= 100000, "Layer braid resolution exceeds 100000 points")
    for row = 0, rows do
        local y, taper = h * row / rows, math.sin(math.pi * row / rows)
        local phase = 2 * math.pi * ((base + row * ctx.params.row_shift) % 1)
        for step = 0, steps do
            local index = row % 2 == 0 and step or steps - step
            local x = w * index / steps
            out:point(origin_x + x, origin_y + y + a * taper * math.sin(k * x + phase))
        end
    end
end
