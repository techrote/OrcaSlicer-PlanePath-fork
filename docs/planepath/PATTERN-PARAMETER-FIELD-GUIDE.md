# Choosing and previewing the existing PlanePath patterns

Source review: draft #29 `ae8a9d7d9079b4678bd8c3dafba2f4966e07e802`.
This is a raw geometric field guide and a read-only arithmetic point
preflight, not a new package, pin migration, printer profile, sliced result
or physical acceptance recommendation.

## Where the controls actually are

In Process → Strength, choose Scripted PlanePath separately for top,
bottom or internal solid fill; Browse / preview opens the corresponding
Pattern Laboratory. Its Parameters and JSON views describe the same
invocation. Select a built-in, preview the sample, then use the normal
slice Preview for actual clipping and extrusion. The sample plots a
teal source path, dashed requested rectangle, orange start and blue end.
A source stream may leave the rectangle where its bounded output policy
allows, and native clipping can fragment it around holes or islands.
The raw preview never shows that clipped path.

The GUI sample has independent width/depth 2–80 mm, default 24×18,
0.45 mm local spacing, grid-coordinate resolution .02 and explicit
layer 0–9999. These are the actual constants in
[PlanePathPatternDialog.cpp](../../src/slic3r/GUI/PlanePathPatternDialog.cpp)
at blob `d991dfbfb9a753ead9f17fd3fc6b677dbf03c015`; they are **sample
context only**, not printer settings. Every built-in uses bounds_min origin.

Local X/Y are **already fill-aligned**. A pattern's axis, mirror, rotation
or transpose modifies local source geometry; it is not a second world XY
angle selector. Host fill orientation rotates the result subsequently.
For autoreorientation, the long-axis family tests whether H > W; a square
tie is local X. Do not interpret positive local wavelength/period as a
world millimetre measure: multiply by the current local grid spacing to
interpret the raw path's length scale. The slicer may apply a different
spacing and effective angle than this sample. Layer index is explicit
zero-based in the GUI; alternating controls act on odd indices.

## Pattern-specific choices

All values below are from the actual pinned manifest and Lua sources, not
suggestions for printer settings. Count is the arithmetic value of each
built-in's point preflight for GUI's default 24×18 mm sample. An asterisk
means source assertion upper bound, not exact emitted point count.

| Built-in | What its parameters actually change | Default raw count estimate |
|---|---|---:|
| Hilbert | No parameter; power-of-two covering square, native parity orientation changes with recursion order | 4096 |
| Peano | Transpose swaps local X/Y; ternary covering square, still covers the same lattice sites | 6561 |
| Moore | Quarter-turns 0–3 rotate the covering square and loop start; explicitly closes once | 4097 |
| Long-axis raster | Auto chooses longer local span, X/Y fixes stroke axis; one interval per ceil(transverse span) | 82 |
| Rectangular spiral | Clockwise mirrors local X; pitch .75–2 modulates inset distance, not extrusion width | 86* |
| Diagonal zigzag | Mirror reflects local Y; alternate layers reverses effective mirror on odd layer index | 134* |
| Sine ribbon | Amplitude 0–.45 in grid units, wavelength 2–64, phase 0–1 cycle; zero amplitude straightens every lane | 2419 |
| Chevron | Same amplitude/wavelength/phase meanings; exactly inserts piecewise-linear kink positions, not curvature subdivisions | 902* |
| Chirp ribbon | Start/end wavelengths 2–64 set local-X frequency progression; equal values remove the chirp | 6355 |
| Layer braid | Amplitude 0–.30, wavelength, phase, row shift and layer shift in cycles; zero shifts freeze the corresponding phase progression | 2091 |
| Seeded ribbon | Seed fixes two deterministic phases, primary wavelength and amplitude govern combined shape; layer shift advances both phases | 2583 |
| Edge bias | Bias −.6…+.6 compresses edges (negative) or centre (positive), constant lane count; local X strokes | 82 |
| Bounded-gap edge raster | Same bias plus X/Y/auto selection; increases count for maximum raw transverse gap ≤1 grid unit, denser areas remain compressed | 110 |
| Fan meander | Spread 0–.6 redistributes endpoints in a monotone fan; zero ordinary X raster; alternate layers flips bias | 82 |
| Lattice meander | X/Y/auto chooses two-row band progression; covering dimensions pad to odd long and even transverse site count | 2310 |

A pattern can be geometrically continuous in this source view and nonetheless
fragment after actual polygon clipping. Even a bounded raw row gap does not
establish a bead's swept coverage, appropriate flow, geometry containment
or strength. Preserve the present independent native metrics.

## Why a large sample can reject

The actual GUI sets a **50,000 point** cap, 2 million instruction budget and
an output byte budget based on its point cap. The built-in Lua scripts
each assert a separate **100,000 point** count/preflight bound. Other
production runtime limits and post-generation clipping limits remain
independent. An 80×80 mm raw GUI sample has width/depth ~177.78 local units:
Hilbert/Moore's smallest covering square is 256 (65,536/65,537 points)
and Peano's is 243 (59,049). These counts are within the built-in's
100,000 threshold yet above the GUI point ceiling. Reducing purely the
raw sample dimensions for exploration does not change a project's
slicing settings. This arithmetic does not diagnose a native error
outside these count gates.

The read-only helper reproduces the existing built-in count preflights
for exact reviewed manifest and Lua Git blobs. It does not execute Lua,
accept new script paths, install anything, rewrite pins or launch the
slicer. Example commands from a repository checkout:

```sh
python scripts/planepath/pattern-tests/raw_point_budget.py hilbert --sample-mm 80 80
python scripts/planepath/pattern-tests/raw_point_budget.py bounded-edge-raster --sample-mm 24 18 --params '{"axis":"y","bias":-0.35}'
python scripts/planepath/pattern-tests/raw_point_budget.py chirp-ribbon --grid 24 16 --resolution 0.02
```

Grid mode compares the calculated point count against the same reference
count ceilings, not an actual GUI input or arbitrary native slice.
The helper marks the three scripts whose assertion is conservative
(chevron, diagonal, spiral), and does not infer rejection solely from a
conservative upper bound crossing 50,000. It refuses changed builtin
bytes rather than estimating unknown versions, and validates supported
schema types and declared bounds. Git blobs are source identity checks
for this helper; not the canonical runtime selection pin. A numeric
input lying on a floating-point ceil threshold can diverge by a last bit.
The actual host runtime remains authoritative.

The built-in raw count expression for curvature-subdivided ribbons
uses resolution, amplitude and wavelength; a smaller tolerance or shorter
wavelength can increase point count. Phase, explicit seed and layer/row
phase shift alter the path, not that count expression. Chevron's phase
can change the actual count of internal kinks, but not its conservative
preflight bound. The estimate never silently coarsens or edits parameters.
It does not certify instruction/memory/work budgets or native coverage.

## Scoped evidence

Python 3.12.16, actual reviewed Git source fetched for all fifteen
manifest/Lua pairs. Focused offline units pass 7/7, including hand-calculated
24×16 raw grid estimates, the GUI-vs-builtin count gate, axis resolution
and tie, conservative estimates, changed resolution and seed, strict
typed/duplicate input refusal, and changed source refusal. Log SHA256
`dd94a0362eb8926383f38786e74b7c1e24398e361d4d10e49a6af0473f92eca2`.
No private Lua execution, native build, GUI, physical print, or G-code
generation in this increment. Prior native qualification is not repeated.
Native GUI acceptance remains a separate outstanding gate.
