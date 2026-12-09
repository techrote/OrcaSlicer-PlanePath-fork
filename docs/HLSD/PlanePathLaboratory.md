# PlanePath programmable toolpath laboratory

PlanePath supplies a bounded Lua path generator to OrcaSlicer's existing solid-fill pipeline. The selectable contexts are top surface, bottom surface and internal solid fill. Native patterns retain their enum values, defaults and implementation. Bridges, narrow-region substitutions, perimeters, flow assignment and G-code planning remain native slicer operations.

The implementation is an experimental geometry and authoring facility. A generated path, successful slice or passing regression suite does not establish printed strength, adhesion, extrusion reliability or manufacturing acceptance.

## Execution and ownership

| Stage | Owner and contract |
| --- | --- |
| Selection | Process/model settings contain a package pin and parameter JSON for each of the three supported contexts. |
| Snapshot | `Print::process()` captures an immutable registry snapshot for the slice. Concurrent authoring publishes a new snapshot without changing a running slice. |
| Resolution | The registry requires `id@version#sha256`, validates every parameter, supplies declared defaults and rejects unknown parameters. |
| Generation | A fresh Lua VM receives read-only context and emits one ordered source polyline with `out:point(x, y)`. |
| Validation | Runtime limits, finite coordinates and declared output bounds are checked. The adapter checks the exact native scaled-coordinate rounding before emitting any native point. |
| Clipping | `FillPlanePath` performs the normal transform, integer conversion and polygon intersection, including holes and disconnected regions. The concrete output clipper is used when required. |
| Extrusion | Normal Orca flow assigns width, height and volume. Package ordering controls survive in extrusion collections and path reversibility. |
| Planning | Orca performs travel planning and emits G-code. The native Preview displays this result. |

Lua receives the requested fill-aligned bounding rectangle, not the polygon topology. Bounds-adaptive patterns can select a long-stroke direction or modulate spacing across that rectangle. Actual contours, holes and islands are handled by the native clipping stage. A continuous source path can become many printable fragments; the adapter does not invent extrusion connections across voids. Ordered built-ins and all imported packages use bounded clipping of directed source segments. This retains repeated visits and avoids a potentially quadratic nearest-source restoration. ABI 1 imports must declare `preserve_source` ordering. An `optimizable` user package is rejected explicitly because native 2-opt path chaining is outside the bounded scripted contract. The trusted optimizable Hilbert reference and native patterns retain their bulk clipping path.

Scripted sparse infill is not part of this interface. The existing sparse anchor path rejects the scripted sentinel. A lower-level aligned-output regression exercises the concrete clipper without enabling sparse scripts in process settings.

## Package contract

A source package consists of `pattern.json` and a sibling `main.lua`. The manifest declares API version 1, a stable ID, version, display metadata, output-domain policy, capabilities and a typed parameter schema. Supported parameter types are number, integer, boolean and enum. The registry accepts at most 32 declared parameters; numeric values must be finite, within their declared range and within the host's absolute numeric ceiling.

When deriving the built-in native Hilbert reference, assign a new ID and change its ordering declaration to `preserve_source` before import. Export writes the canonical manifest and exact Lua source bytes; it does not rewrite that policy silently.

The content pin is SHA-256 over the canonical manifest, a NUL separator and the exact source bytes. Execution requires the complete pin. A bare ID is only a metadata lookup. Modifying a package therefore does not silently change an existing project's invocation. Built-in resources use LF line endings on every checkout so package identity is not dependent on Windows Git line-ending conversion.

Package IDs are logical identifiers, never filesystem paths. Installed filenames are derived from a hash of the ID, avoiding Windows device names and case-insensitive filename collisions. Explicit import validates the package, serializes a bounded envelope, stages it under an exclusive temporary directory, atomically replaces the installed file and then publishes a new immutable registry snapshot. A failed save leaves the previous file and snapshot available. The installed envelope has a shared 256 KiB save/load ceiling, including JSON escaping.

Projects contain selection pins and parameters, not executable Lua. Opening a project does not install a package. Replacing an installed package is an explicit authoring action; projects pinned to its earlier bytes must be rebound deliberately.

### Minimal generator shape

```lua
function generate(ctx, out)
    local y = (ctx.min_y + ctx.max_y) / 2
    out:point(ctx.min_x, y)
    out:point(ctx.max_x, y)
end
```

This illustrates the API shape only. One line does not provide general surface coverage. A useful package must deliberately define its geometry, parameter range, domain and intended visual or directional purpose.

| Context field | Meaning |
| --- | --- |
| `min_x`, `min_y`, `max_x`, `max_y` | Requested rectangle in fill-aligned local grid coordinates. |
| `resolution` | Requested geometric resolution in those same grid coordinates. |
| `layer_index` | Current slicer layer index. |
| `layer_z`, `layer_height` | Layer position and height in millimetres. |
| `line_width` | Native flow width in millimetres. |
| `spacing` | Millimetres per local grid coordinate, including the actual density-adjusted output scale. |
| `density` | Effective fill fraction. |
| `angle` | Actual native fill rotation in radians, including layer rotation settings. Coordinates are already aligned. |
| `surface` | `top`, `bottom` or `internal_solid`. |
| `params` | Read-only validated parameter values. |
| `seed` | Explicit deterministic seed. A declared integer `seed` parameter supplies this value. |

The output-domain policies are `rectangle`, `power2_square` and `power3_square`. Rectangle output permits a bounded margin for edge sampling. Recursive covering-square policies admit the smallest covering square, with the native minimum radix side, while leaving the requested rectangle unchanged. The output envelope is trusted host metadata and is not a writable Lua capability.

## Runtime isolation and failure behavior

Each invocation owns its VM, allocator, output buffer and accounting. Exposed functions are the small explicit arithmetic/type/assertion set in `ScriptRuntime.cpp`; the runtime does not open standard Lua libraries. Scripts have no filesystem, network, process, clock, module loader, ambient random generator or slicer object access. The context and output interfaces are sealed proxies. Private Lua profile `5.5.1-pp2` uses bytewise string ordering and rejects implicit number/string coercions, avoiding ambient-locale behavior without changing the process locale.

| Default ceiling | Value |
| --- | ---: |
| Source bytes | 64 KiB |
| Retained Lua allocation capacity, including host allocation headers | 8 MiB |
| Reserved output storage | 2 MiB |
| Emitted points | 100,000 |
| Lua instruction budget | 4,000,000 |
| Charged native binding work | 300,000 units |
| Default instruction hook interval | 128 instructions |
| Diagnostic payload | 255 bytes |

Budget failures, invalid source, unknown pins, malformed parameters, nonfinite coordinates and out-of-domain output terminate the invocation. Failed runtime calls return no partial path. The adapter validates all scaled coordinates before transferring points and rejects an output that collapses to fewer than two usable native points. A nonempty generated path that clips completely outside its fill boundary is rejected explicitly. There is no native-pattern fallback for a failed script.

Post-generation clipping has separate defaults of 100,000 source points, 8,192 boundary vertices, 33,554,432 source-segment/boundary-edge pairs, 200,000 result points and 100,000 result fragments. It polls cancellation around each bounded native call and during host loops. Its current explicit unsupported case is positive-length source/boundary collinearity: independent native segment clipping can otherwise silently drop a boundary run whose inclusion depends on neighboring segments. Point contacts remain supported. This restriction is an implementation limitation, not a statement that such geometry is unprintable.

Cancellation is cooperative through the trusted host callback and atomic cancellation input. It is polled at instruction hooks, charged native operations and execution boundaries. These bounds do not constitute hard operating-system preemption of arbitrary native code; the host exposes only bounded bindings.

Reproducibility is defined for identical package bytes, parameters, context and build. The runtime has no ambient entropy. Floating-point transcendentals use the build's standard math implementation, so universal bit identity across different operating systems or architectures is not promised. Raw-coordinate comparisons and native integer-path comparisons are recorded separately.

## Authoring and preview

The pattern laboratory is reached beside each scripted solid-fill selection. It provides a package browser, schema-based controls, canonical parameter JSON, explicit import/export/reload and a raw geometric sample. A declared seed is serialized with the invocation and used consistently by preview and slicing. Model and plate changes to the package pin and parameters are grouped into one undo operation.

Sample bounds and sample layer controls affect only the editor preview. That preview deliberately shows the raw source path; it is not a clipped, extruded or machine-ready slice. Use the normal slicer Preview to assess the actual model, perimeter constraints, extrusion and travel.

The built-in corpus covers recursive space-filling paths, directional raster arrangements, spirals, boundary zigzags, phase-modulated ribbons, layer-dependent structures and explicit seeded variation. Individual package READMEs describe their parameters and geometric limitations. The library does not attach material strength claims to an orientation, coverage value or visual pattern.

## Qualification and metric definitions

Three complementary harnesses exercise different contracts:

- `scripts/planepath/lua-runtime-tests` tests the production sandbox, resource accounting, cleanup, cancellation and hostile inputs against the pinned Lua C core.
- `scripts/planepath/registry-tests` compiles the actual registry/runtime, verifies package parsing and transaction behavior, and generates every built-in through normal resolution.
- `scripts/planepath/pattern-tests` extracts the exact native unsmoothed Hilbert source for the reference gate, then records raw coordinates and property checks for the pattern corpus.

The normal Orca test targets add production factory, immutable invocation, native clipping, extrusion and full slicing/export coverage. `tests/fff_print/test_scripted_plane_path.cpp` measures all built-ins and two native references across rectangles, holes, concavity, islands and narrow regions, at multiple angles and fill densities. The focused aligned case deliberately exercises `InfillPolylineClipper`. Scripted and native unsmoothed Hilbert geometry is compared while permitting their documented ordering policies to differ.

When `PLANEPATH_EVIDENCE_DIR` is set, the native test writes source-tagged SVGs and JSON tables, plus G-code and native 3MF roundtrip examples from ordinary multi-layer slicing. The geometry matrix uses package defaults. The seeded-ribbon multi-layer project instead uses distinct explicit seeds, amplitudes, wavelengths and layer phases for its top, bottom and internal contexts; its JSON report records those objects. This exercises authored settings through export, reload and the packaged executable check. CI uploads this directory as a separate evidence artifact. A source file or authored test is not proof of a passing execution: use the corresponding workflow logs and artifacts for the exact commit.

| Metric | Interpretation and limit |
| --- | --- |
| Fragment count | Number of actual clipped extrusion polylines. One continuous raw path need not remain continuous after clipping. |
| Longest contiguous fraction | Longest clipped polyline length divided by total extrusion polyline length. |
| Path length | Sum of actual extrusion centerline lengths in millimetres. Raw generator lengths are labeled separately in grid units. |
| Ordered fragment travel | Straight XY distance between consecutive clipped fragments in the measured collection order. This is not the final planner's routed travel. |
| G-code travel | Modal accounting of linear G0/G1 XY moves without positive extrusion and with known endpoints. Homing/probing motion and unknown-origin segments are excluded and counted explicitly. Arcs are rejected rather than approximated. |
| Extrusion volume | Sum of native extrusion-entity volumes assigned by Orca flow. It is a commanded geometric quantity, not a measured deposited volume. |
| Coverage | Union of nominal extrusion-width sweeps intersected with the source region, divided by region area. It is a 2D geometric measure and does not establish bonding or printability. |
| Boundary validity | Difference between centerlines and a narrowly expanded source polygon; holes and island gaps remain excluded. This does not validate the entire machine process. |

Regression diagnostics retain the source commit and package pin. Parameter differences, line width, layer height, density, ordering and fixture geometry must accompany comparisons. A shorter raw path alone is not evidence of lower final travel, lower print time or equal coverage.

## Evaluator identity

The Windows evaluator packager records the actual source commit and tree, build workflow and SHA-256 of each delivered file. It rejects dirty relevant source inputs, existing user data, linked/reparse-point payloads and invalid package paths. The verifier rejects altered, absent and unexpected packaged files while permitting the isolated writable user-data directory.

`Verify-Evaluator.ps1` verifies the payload. `000-PlanePath.bat` prepares its separate user-data directory and starts the packaged application with the supported data-directory option. The Windows build smoke-checks the actual launcher against the built application's CLI. The evaluator includes the pattern corpus, example geometry, authoring instructions and Lua notices. Native sliced project/G-code evidence is delivered by the matching test artifact.

The supplied manifest establishes integrity relative to that manifest. It is not a signature from the upstream OrcaSlicer project, a proof of an uncompromised build service or manufacturing certification. Qualification remains tied to the recorded source and executed tests.
