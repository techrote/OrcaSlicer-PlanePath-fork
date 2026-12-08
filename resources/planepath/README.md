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
| [Diagonal boundary zigzag](patterns/diagonal-zigzag/README.md) | Parallel diagonal chords are joined along the rectangle boundary in a continuous alternating traversal. | Alternate layers, Mirror diagonal |
| [Sine ribbon](patterns/sine-ribbon/README.md) | Smooth parallel wave ribbons with zero displacement at the region's upper and lower rows. | Wave amplitude, Phase, Wavelength |
| [Chevron meander](patterns/chevron-meander/README.md) | Exact piecewise-linear chevrons form continuous rows with controllable amplitude, period and phase. | Wave amplitude, Phase, Wavelength |
| [Chirped ribbon](patterns/chirp-ribbon/README.md) | A smoothly changing spatial frequency moves from broad waves to fine waves across each row. | Wave amplitude, Phase, Ending wavelength, Starting wavelength |
| [Layer braid](patterns/layer-braid/README.md) | Neighboring ribbons use a phase progression, while explicit layer index advances the braid through a stack. | Wave amplitude, Phase per layer, Phase, Phase per row, Wavelength |
| [Edge-biased continuous raster](patterns/edge-bias/README.md) | A smooth monotone row distribution trades denser boundary lanes against denser central lanes. | Distribution bias |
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
Lua. The registry binds exact manifest/source content to its SHA-256 selection
identity; changing a script cannot silently rebind an already pinned selection.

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
complete bead coverage for every decorative parameter choice. Use the native
clipped evaluator and final slice preview to assess coverage, fragmentation,
travel and extrusion.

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
nonadjacent intersection checks, explicit seeds/layers and atomic budget
rejection. Its `evidence/` output includes the executed result matrix, exact
source hashes, raw coordinate JSON files, SVG previews and a standalone
`index.html`. These artifacts are explicitly labelled as raw pre-clipping
evidence. The slicer evaluator supplies the separate native clipping and
extrusion measurements.
