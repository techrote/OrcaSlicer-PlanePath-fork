# PlanePath experimental evaluator

Run **000-PlanePath.bat** to open OrcaSlicer with a separate **userdata** profile
directory beside the application. Command-line runs also write their debug log to
**userdata/cli.log**. Complete the normal printer/profile setup for
your own equipment. The launcher does not connect to a printer or start a print.

A fresh evaluator profile has single-instance mode off. Keep it off when using
multiple profiles from this same executable. Enabling it can route a later launch
to the profile already running from that executable, even when the data
directories differ.

## Explore the patterns

1. Open a model from **PlanePath-examples** or load your own STL/3MF.
2. In **Process → Strength**, select **Scripted PlanePath** for the top surface,
   bottom surface, or internal solid fill. Each context has its own package and
   parameters. Enable Advanced settings if these controls are hidden.
3. Use the adjacent **Browse / preview** control to choose a pattern, inspect its
   parameters, and preview the generated path.
4. Slice normally and inspect **Preview** for the actual clipped extrusion and
   travel. The pattern editor's geometric sample is not a sliced print.

Perimeters, bridge substitutions, narrow-region handling, line width, flow and
G-code remain OrcaSlicer's responsibility. A rejected pattern or invalid parameter
must stop slicing with an error; do not treat missing fill as a successful slice.

Script density sets nominal spacing; it does not guarantee surface coverage.
Even a 100% density request can leave gaps, particularly in narrow or thin
regions. Normal narrow-region substitutions remain enabled by default; the
native geometry qualification matrix disables them intentionally to measure the
scripted paths directly. The raw sample does not measure clipped coverage or
extrusion volume. Inspect the actual sliced Preview for your model and settings.

## Author a package

Use **Export source** in the pattern laboratory to copy the selected manifest and
`main.lua` into an empty directory. Give a derived built-in pattern a new package
ID. When deriving from the native-reference Hilbert package, also change
`traits.ordering` from `optimizable` to `preserve_source`: imported ABI 1 packages
require preserved source ordering. Export writes the package's canonical
manifest and exact Lua source without changing those declarations. Edit the files with a text
editor, then choose **Import package** and select the manifest. The source must
remain beside it as `main.lua`. Import validates
the manifest, parameter schema and bounded source before saving a package;
execution still passes through the deterministic runtime when previewing or
slicing.

Import is an explicit installation action. **Cancel** leaves the project's
selection unchanged, while an imported package remains installed. Replacing an
existing user package requires confirmation; projects pinned to its previous
hash must be rebound explicitly. Active slices retain their original immutable
package snapshot. **Reload installed** reads the installed package directory
again; opening a project never imports executable source.

The saved parameter form and JSON describe the same invocation. If a package
declares an integer `seed` parameter, its saved value sets `ctx.seed` identically
in the sample preview and slicing. Seeded packages derive their repeatable
sequence from that explicit value. Sample dimensions and layer index only
control the geometric sample. Use the normal slicer Preview to
inspect paths produced for the actual model and layer settings.

## Source and artifact identity

**PLANEPATH-EVALUATOR.json** records the exact source commit/tree, workflow run and
SHA-256 of each packaged file. It also records the actual installed Lua profile,
upstream source digest, private recipe digest and linked static archive digest;
packaging rejects a profile that disagrees with the checked-out source.
In PowerShell, run:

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
