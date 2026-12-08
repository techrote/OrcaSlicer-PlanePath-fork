-- SPDX-License-Identifier: AGPL-3.0-or-later
function generate(ctx, out)
    local origin_x, origin_y = ctx.min_x, ctx.min_y
    local w = math.max(1, ctx.max_x - origin_x)
    local h = math.max(1, ctx.max_y - origin_y)
    local a, period, phase = ctx.params.amplitude, ctx.params.wavelength, ctx.params.phase
    local rows = math.ceil(h)
    local count = math.ceil(2 * w / period) + 2
    assert((rows + 1) * (count + 2) <= 100000, "Chevron meander exceeds 100000 points")
    local xs, n = {0}, 1
    local first = (math.floor(2 * phase) + 1) / 2 - phase
    for kink = 0, count do
        local x = (first + kink / 2) * period
        if x > 0 and x < w then n = n + 1 xs[n] = x end
    end
    n = n + 1 xs[n] = w
    for row = 0, rows do
        local y, taper = h * row / rows, math.sin(math.pi * row / rows)
        for step = 1, n do
            local index = row % 2 == 0 and step or n + 1 - step
            local x = xs[index]
            local triangle = 1 - 4 * math.abs((x / period + phase) % 1 - 0.5)
            out:point(origin_x + x, origin_y + y + a * taper * triangle)
        end
    end
end
