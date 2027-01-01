-- SPDX-License-Identifier: AGPL-3.0-or-later
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local w = math.max(1, ctx.max_x - origin_x)
    local h = math.max(1, ctx.max_y - origin_y)
    local a, k = ctx.params.amplitude, 2 * math.pi / ctx.params.wavelength
    local state = ctx.params.seed
    assert(state >= 1 and state <= 2147483646 and state == math.floor(state), "Invalid ribbon seed")
    state = (state * 48271) % 2147483647
    local phase1 = state / 2147483647
    state = (state * 48271) % 2147483647
    local phase2 = state / 2147483647
    local advance = (ctx.layer_index * ctx.params.layer_shift) % 1
    phase1, phase2 = 2 * math.pi * (phase1 + advance), 2 * math.pi * (phase2 + advance)
    local ratio = math.sqrt(2)
    local curvature = a * k * k * (0.65 + 0.35 * ratio * ratio)
    local steps = math.max(1, math.ceil(w * math.sqrt(curvature / (8 * ctx.resolution))))
    local rows = math.ceil(h)
    assert((rows + 1) * (steps + 1) <= 100000, "Seeded ribbon resolution exceeds 100000 points")
    for row = 0, rows do
        local y, taper = h * row / rows, math.sin(math.pi * row / rows)
        for step = 0, steps do
            local index = row % 2 == 0 and step or steps - step
            local x = w * index / steps
            local signal = 0.65 * math.sin(k * x + phase1) + 0.35 * math.sin(ratio * k * x + phase2)
            out:point(origin_x + x, origin_y + y + a * taper * signal)
        end
    end
end
