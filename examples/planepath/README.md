# PlanePath example models

These are geometry-only 3MF projects with STL equivalents. They contain no printer
profile, executable script, or saved PlanePath selection. Open one in the
experimental OrcaSlicer build and use your own printer and material settings.

| Model | Geometry | Useful comparison |
|---|---|---|
| rectangle-tile | 36 × 28 × 2.4 mm | Baseline continuity, directional patterns and decorative top surfaces |
| annular-washer | 44 mm outer diameter, 18 mm hole, 2.4 mm high | Clipping around a hole and travel between separated fragments |
| concave-elbow | 40 × 34 × 2.4 mm L shape | Concave boundaries, path ordering and boundary coverage |
| two-islands | Two 18 × 22 × 2.4 mm islands separated by 8 mm | Separate bodies, alignment, ordering and inter-island travel |

The washer uses a regular 64-sided polygonal approximation. Its source definition
is the authority; it is not an exact circular CAD surface.

## Native projects from the slicing qualification run

The native **PlanePathEvidence** test run generates a `*-project.3mf` file
for each of the fourteen scripted packages when **PLANEPATH_EVIDENCE_DIR** is set.
These use OrcaSlicer's own project exporter and contain the 16 × 12 × 1.6 mm
multilayer slicing fixture, the test configuration, and exact package selections
for top, bottom and internal solid fill. Their model metadata records the source
commit. They contain package identities and parameters, without embedded Lua.

The 2D geometry matrix uses package defaults. In the multilayer project set,
`seeded-ribbon-project.3mf` deliberately contains different explicit seeds,
amplitudes, wavelengths and layer phases for its top, bottom and internal
contexts. The accompanying G-code metrics record all three parameter objects.
The other thirteen projects use package defaults. The separate packaged-CLI
check reopens the Hilbert and authored seeded-ribbon projects and verifies their
effective configuration in newly exported G-code.

The same run loads each project with Orca's importer, checks that all three
selections and parameter sets survive, and slices the reloaded project again.
A successful native evidence artifact therefore contains project files produced
and checked by the executable built from that commit. The four models in this
directory remain independent geometry inputs.

Open a generated native project with the matching evaluator to reproduce the
geometric experiment. Its generic test configuration is for comparison; choose
and review your own printer and material profile before physical use.

## Suggested comparisons

Begin with the native Hilbert pattern and scripted Hilbert using identical
line-width, layer-height, perimeter, density and angle settings. Inspect the same
top layer in Orca's G-code Preview. Then compare the continuous snake and wave
families on the rectangle; inspect the washer and elbow for clipped ends, holes
and any uncovered areas. Use separate top, bottom and internal-solid selections
to check that the contexts remain independent.

For useful measurements, record **actual sliced** extrusion length and volume,
travel between fragments, connected paths, area coverage and the precise package
selection and JSON. The raw sample in the authoring dialog precedes printable
region clipping; it cannot establish final extrusion volume or inter-fragment
travel. Native bridge, narrow-solid and helper-fill substitutions remain active.

No model here demonstrates printed mechanical strength or manufacturing
acceptance. These are small, reproducible geometry probes.

## Regenerate and verify

From a checkout, run:

~~~sh
python scripts/planepath/create-example-projects.py
~~~

The generator checks every mesh for nondegenerate faces, consistent winding,
exactly two incident faces per edge and positive signed volume. It writes
**geometry-validation.json** and deterministically rebuilds both formats.
The 3MF payload contains core model XML only; saving it from Orca will add that
application's current project settings.
