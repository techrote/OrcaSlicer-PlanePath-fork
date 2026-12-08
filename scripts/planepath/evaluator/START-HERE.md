# PlanePath experimental evaluator

Run **000-PlanePath.bat** to open OrcaSlicer with a separate **userdata** profile
directory beside the application. Complete the normal printer/profile setup for
your own equipment. The launcher does not connect to a printer or start a print.

## Explore the patterns

1. Open a model from **PlanePath-examples** or load your own STL/3MF.
2. In **Process → Strength**, select **Scripted PlanePath** for the top surface,
   bottom surface, or internal solid fill. Each context has its own package and
   parameters.
3. Use the adjacent **Browse / preview** control to choose a pattern, inspect its
   parameters, and preview the generated path.
4. Slice normally and inspect **Preview** for the actual clipped extrusion and
   travel. The pattern editor's geometric sample is not a sliced print.

Perimeters, bridge substitutions, narrow-region handling, line width, flow and
G-code remain OrcaSlicer's responsibility. A rejected pattern or invalid parameter
must stop slicing with an error; do not treat missing fill as a successful slice.

## Source and artifact identity

**PLANEPATH-EVALUATOR.json** records the exact source commit/tree, workflow run and
SHA-256 of each packaged file. In PowerShell, run:

~~~powershell
powershell -NoProfile -File .\Verify-Evaluator.ps1
~~~

The verifier checks the package, leaving the writable **userdata** directory alone.
It rejects missing, changed or unexpected packaged files. These checks establish
file integrity relative to the supplied manifest, not manufacturing acceptance.
Record the manifest's source commit when reporting a problem.

## Evaluation record

For a useful report, retain the model/project, selected top/bottom/internal
patterns and parameters, slice settings, G-code, and screenshots of the problem.
Include whether an ordinary native pattern produces the same issue. Geometry
coverage and path metrics do not establish printed strength, adhesion, reliable
extrusion or material-specific performance.

This is an experimental derivative build in **Draft / HOLD**, not an official
OrcaSlicer release. Inspect generated G-code and qualify the physical process
before using output for manufacturing.
