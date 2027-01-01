-- SPDX-License-Identifier: AGPL-3.0-or-later
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local w = math.max(1, ctx.max_x - origin_x)
    local h = math.max(1, ctx.max_y - origin_y)
    local a = ctx.params.amplitude
    local k0, k1 = 2 * math.pi / ctx.params.wavelength_start,
                   2 * math.pi / ctx.params.wavelength_end
    local rate = (k1 - k0) / w
    local phase = 2 * math.pi * ctx.params.phase
    local curvature = a * (math.max(k0, k1)^2 + math.abs(rate))
    local steps = math.max(1, math.ceil(w * math.sqrt(curvature / (8 * ctx.resolution))))
    local rows = math.ceil(h)
    assert((rows + 1) * (steps + 1) <= 100000, "Chirped ribbon resolution exceeds 100000 points")
    for row = 0, rows do
        local y, taper = h * row / rows, math.sin(math.pi * row / rows)
        for step = 0, steps do
            local index = row % 2 == 0 and step or steps - step
            local x = w * index / steps
            local angle = phase + k0 * x + 0.5 * rate * x * x
            out:point(origin_x + x, origin_y + y + a * taper * math.sin(angle))
        end
    end
end
