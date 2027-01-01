# PlanePath programmable pattern library

The built-in packages are geometry-only Lua programs. They use the deterministic
production sandbox and leave region clipping, holes, perimeters, flow, extrusion
and G-code to OrcaSlicer. Top, bottom and internal-solid selections remain
independent. No package can select printer commands or change manufacturing
parameters.

## Patterns

| Package | Geometry | Main controls |
|---|---|---|
| [Hilbert](patterns/hilbert/README.md) | Native raw-path parity reference | No parameters |
| [Peano - ternary meander](patterns/peano/README.md) | A recursive nine-cell meander that visits every site of a ternary covering square with unit steps. | Transpose axes |
| [Moore - closed Hilbert loop](patterns/moore/README.md) | Four oriented Hilbert sub-squares form a closed, unit-step loop with no repeated site except closure. | Quarter turns |
| [Long-axis raster](patterns/long-axis-raster/README.md) | A continuous serpentine chooses the longer local region dimension to reduce turn count. | Long-stroke axis |
| [Rectangular inward spiral](patterns/rectangular-spiral/README.md) | An inward rectangular spiral follows nested boundary-parallel lanes without independent loop starts. | Clockwise, Lane pitch |
| [Diagonal boundary zigzag](patterns/diagonal-zigzag/README.md) | Parallel diagonal chords join at alternating rectangle-boundary endpoints in one continuous traversal. | Alternate layers, Mirror diagonal |
| [Sine ribbon](patterns/sine-ribbon/README.md) | Smooth parallel wave ribbons with zero displacement at the region's upper and lower rows. | Wave amplitude, Phase, Wavelength |
| [Chevron meander](patterns/chevron-meander/README.md) | Exact piecewise-linear chevrons form continuous rows with controllable amplitude, period and phase. | Wave amplitude, Phase, Wavelength |
| [Chirped ribbon](patterns/chirp-ribbon/README.md) | A smoothly changing spatial frequency moves from broad waves to fine waves across each row. | Wave amplitude, Phase, Ending wavelength, Starting wavelength |
| [Layer braid](patterns/layer-braid/README.md) | Neighboring ribbons use a phase progression, while explicit layer index advances the braid through a stack. | Wave amplitude, Phase per layer, Phase, Phase per row, Wavelength |
| [Edge-biased continuous raster](patterns/edge-bias/README.md) | A smooth monotone row distribution trades denser boundary lanes against denser central lanes. | Distribution bias |
| [Bounded-gap edge raster](patterns/bounded-edge-raster/README.md) | A directional monotone raster compensates for biased row distribution to bound raw transverse spacing. | Long-stroke axis, Distribution bias |
| [Directional fan meander](patterns/fan-meander/README.md) | Non-parallel straight lanes form a continuous fan whose transverse order remains monotone. | Alternate layers, Fan spread |
| [Seeded two-scale ribbon](patterns/seeded-ribbon/README.md) | Two incommensurate sinusoidal scales create reproducible non-repeating ribbon contours from an explicit seed. | Contour amplitude, Phase per layer, Seed, Primary wavelength |
| [Two-row lattice meander](patterns/lattice-meander/README.md) | Short orthogonal strokes traverse every lattice site in alternating two-row bands without a long inter-band jump. | Band direction |

All non-reference packages request source-order preservation. The Hilbert
reference keeps native optimizable ordering. Every package emits one continuous
source path; clipping can split it. Moore repeats its first coordinate once to
close the loop. The other Hamiltonian curves visit each covering lattice site
once. Spiral and raster source paths deliberately include their lane connectors;
native clipping decides which connector portions lie inside a printable region.

## Package and coordinate contract

Each package contains `pattern.json`, `main.lua` and this human-readable
documentation. The manifest declares ABI 1, stable ID/version, metadata, traits,
parameter schema and a bounded domain policy. Package discovery never executes
Lua. The registry binds the canonical manifest and exact Lua source bytes to its
SHA-256 selection identity; changing a script cannot silently rebind an already
pinned selection.

Scripts receive the requested rectangle in fill-aligned, density-adjusted grid
coordinates. They do not receive world/printer XY. The host allows a finite output
cover separately: the declared rectangle guard, a power-of-two covering square,
or a power-of-three covering square. This separation preserves the native
Hilbert convention on non-square regions without granting an unbounded output
domain. Tiny rectangular requests use at most a one-cell minimum extent; the
two-row lattice uses odd/even cover parity within the declared guard.

Numeric, integer, Boolean and enum parameters have explicit defaults and bounds.
The registry validates the complete parameter object before Lua starts. Defaults
and overrides are reproducible invocation inputs. Seeded ribbon uses an explicit
bounded integer seed; layer-dependent patterns use the supplied layer index.

The runtime rejects instruction, native-work, memory, point, output-byte and
coordinate failures with no retained partial path. Built-in count preflights are
additional early diagnostics; they never replace host quotas. Curved ribbons use
analytic second-derivative bounds for subdivision. A requested tolerance that
needs too many points fails instead of being silently coarsened.

## Geometric interpretation

The patterns include references, decorative paths and experiments in directional
or spatially varying fill. Varying pitch and biased lane distributions deliberately
change local geometric coverage. A solid-fill selection alone does not establish
complete bead coverage for every decorative parameter choice. Requesting **100%
infill density also does not guarantee complete width-swept coverage** for an
arbitrary decorative script. No coverage target silently modifies, densifies or
substitutes the authored path. Authors must assess the measured native coverage
and final slice preview for their intended use, including local gaps,
fragmentation, travel and extrusion.

Raw continuity, lattice coverage, non-intersection and repeatability are
computational geometry properties. They do not establish printability on a
particular machine, adhesion, printed strength or manufacturing acceptance.
No structural claim is inferred from the appearance of a motif.

## Reproducible qualification

The focused harness builds the exact production `ScriptRuntime.cpp` against the
pinned static Lua dependency. It extracts the current native Hilbert integer
generators byte-for-byte from `FillPlanePath.cpp` for the independent raw oracle,
recording both whole-source and excerpt hashes. Full Orca tests additionally
compare the scripted registry package to the actual native `FillHilbertCurve`.

```sh
cmake -S scripts/planepath/pattern-tests -B build-patterns \
  -DPLANEPATH_LUA_PREFIX=/path/to/OrcaSlicer_dep/usr/local \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-patterns --config Release
ctest --test-dir build-patterns -C Release --verbose
```

The library matrix exercises default geometry, long/thin/degenerate bounds,
parameter extremes, deterministic repetition, translation, recursive coverage,
nonadjacent intersection and adjacent-backtracking checks, explicit seeds/layers and atomic budget
rejection. Its `evidence/` output includes the executed result matrix, exact
source hashes, raw coordinate JSON files, SVG previews and a standalone
`index.html`. These artifacts are explicitly labelled as raw pre-clipping
evidence. The slicer evaluator supplies the separate native clipping and
extrusion measurements.

## Cross-platform reproducibility

Reproducibility is an exact same-input, same-build contract. The complete
invocation includes the pinned package, parameters, requested bounds, resolution,
layer context and seed. Repeating that invocation must emit the same coordinate
sequence; the property matrix checks this on every platform.

This contract does not promise that every operating system's transcendental math
library returns the same last floating-point bit. Sine-based motifs use the
platform `libm` reached through the pinned Lua runtime. Cross-platform raw float64
identity, Orca integer-coordinate identity and final clipped/extruded geometry are
separate measurements. No pattern is quantized to conceal a raw difference.

The source-matched corpus run
[48188577027](https://github.com/techrote/OrcaSlicer-PlanePath-fork/actions/runs/48188577027)
at commit `3051be78615a06ec42719ffa169aecd9af3e724c` measured the default
24 × 16 grid samples as follows:

| Comparison | Raw float64 sequences identical | Largest raw coordinate difference | Integer projections identical |
|---|---:|---:|---:|
| Linux Release / Windows Release | 12 of 14 | 8.881784197001252e-16 grid units | 14 of 14 at each requested scale |
| Linux Release / Linux ASan+UBSan | 14 of 14 | 0 | 14 of 14 at each requested scale |

On Windows, one coordinate of sine ribbon differed by
4.440892098500626e-16 grid units and one coordinate of layer braid differed by
8.881784197001252e-16 grid units. The tested projections used grid steps of
0.45, 0.406 and 0.73818 mm and Orca's default 1e-6 mm integer-coordinate units.
These finite observations do not guarantee identical snapping at every input or
half-unit rounding boundary, and do not replace native clipping or G-code
comparisons.

That earlier Windows artifact used CRLF checkout bytes, so its recorded Lua and
manifest byte hashes differ from Linux. Its recorded Git commit and tree match.
The cumulative integration now forces LF for packaged resources. The later
[corpus run 48200367193](https://github.com/techrote/OrcaSlicer-PlanePath-fork/actions/runs/48200367193)
verified identical Lua and manifest byte hashes for all 14 Windows/Linux packages;
the raw sequence and selected integer-projection agreement above remained
unchanged. Its recorded checkout is merge commit
`29f52ea82fa57052fdaaed2a1d929c4a98151dcd`, whose source tree
`b835b65ab2584fc18cdc028b217cd6b15fce066c` is identical to head
`b42e007469699158bc96013486a2c4ea63c86bad`. The 14 Linux default coordinate
sequences also match the earlier 3051 run exactly. Those historical runs contain
rectangular spiral 1.0.0, whose 432-unit raw length included an unintended
eight-unit terminal retrace. Version 1.0.1 ends that final strip after one
traversal: the corrected default length is 424 units with the same centerline
set. Historical 1.0.0 observations do not qualify the changed package; its
updated source hash, version and targeted terminal-strip tests require a new
source-matched run. User-imported package
identities continue to use the canonical manifest and exact Lua source bytes.

The offline comparer accepts the workflow ZIPs directly or extracted artifact
roots, validates sample coordinate hashes and invocation equality, and records
source provenance. It reports checkout-byte differences independently. A
projection uses the exact `floor(raw * scale_out + 0.5)` rule from
`InfillPolylineOutput::scaled`, not Python's ties-to-even `round`.

```sh
python3 scripts/planepath/pattern-tests/compare_artifacts.py \
  raw-linux.zip raw-windows.zip \
  --grid-step-mm 0.45 --grid-step-mm 0.406 --grid-step-mm 0.73818 \
  --require-snapped-identical --output raw-cross-platform.json
```

Use `--scale-out` to compare an exact coefficient captured from the native
adapter. `--require-raw-identical` and `--require-package-bytes-identical` add
strict gates when those properties are required. A failed requested gate returns
status 1 while retaining the report; invalid or mismatched evidence returns
status 2. The comparer executes neither scripts nor slicer geometry and cannot
establish printed strength or manufacturing acceptance.

For the current built-ins, see the [pattern parameter field guide](../../docs/planepath/PATTERN-PARAMETER-FIELD-GUIDE.md).
It explains local-axis/layer controls, the GUI's separate 50,000-point
sample cap, and an offline source-identity-gated arithmetic point preflight.
The preflight is not native runtime or swept-coverage qualification.
