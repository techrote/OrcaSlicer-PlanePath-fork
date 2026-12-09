# PlanePath Lua runtime: execution and trust boundary

The internal production target is `planepath_script_runtime`, linked privately into
`libslic3r`. The public C++ interface is
`src/libslic3r/Script/ScriptRuntime.hpp`; it does not expose Lua pointers or
allocator internals. PP-005 creates and destroys a **new isolated Lua state for
every call**, including failure paths. `PatternRegistry` resolves immutable package
bytes and typed parameters; the Scripted PlanePath fill adapter invokes this
runtime and then uses Orca's geometry, clipping and extrusion pipeline.

## Dependency and identity

The dependency superbuild obtains exact PUC Lua **5.5.1**, SHA-256
`1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce`,
applies the upstream GC fix `0b29f408433e92953cc72b1d3e06c7ac8139e439`,
and exports static `PlanePathLua::Lua` with profile `5.5.1-pp2`. Orca's main
CMake build uses only that package under the explicitly configured dependency
prefix; no `FindLua`, system fallback, runtime download, interpreter executable
or Lua DLL is required. The complete MIT notice and patch provenance are
packaged under `resources/licenses/` as well as the dependency prefix.

## Invocation contract

`execute(source, context, limits, cancel, cancellation)` borrows immutable inputs for the
duration of its synchronous call. Source is 1–65536 bytes by default,
text-only, with no embedded NUL and no binary signature. The script may define
`function generate(ctx, out)` and use the following allowlist:

- Lua syntax: local variables, closures, deterministic numeric loops, literal
  arrays/maps and ordinary language operators, with strict typed arithmetic;
- global functions: `type`, `assert`, `error`;
- `math`: `abs`, `floor`, `ceil`, `sqrt`, `sin`, `cos`,
  `min`, `max`, numeric `pi`;
- read-only fields `ctx.min_x/min_y/max_x/max_y/resolution/layer_index`;
- read-only physical metadata `ctx.layer_z`, `ctx.layer_height`,
  `ctx.line_width`, `ctx.spacing` in millimetres (`spacing` is the physical
  distance between adjacent local grid coordinates), `ctx.density` as a fraction
  in `[0,1]`, and `ctx.angle` in radians;
- explicit unsigned 32-bit `ctx.seed` and `ctx.surface` equal to `top`,
  `bottom` or `internal_solid`;
- read-only `ctx.params.<name>` for validated finite numbers, booleans and
  bounded ASCII enum strings;
- bounded `out:point(x,y)`, representing a sequence of finite, fill-local
  coordinates.

The output is one continuous source path. There is no path-break, travel,
extrusion or printer-control callback. Bounds, resolution and output points
are **fill-aligned local grid coordinates**. Physical metadata does not change
that coordinate frame; scripts must not treat a point as printer-space XY.
The adapter supplies the physical values for the effective fill invocation.
The seed is input data, not permission to read an ambient random generator.
String ordering is bytewise, including embedded NUL segments. String-to-string
concatenation is supported, but implicit number-to-string and string-to-number
conversions are rejected, so locale-specific decimal marks cannot alter a
script's branch or loop. Numeric literals use Lua's dot syntax, including
hexadecimal floating-point literals. This language policy is part of dependency
profile `5.5.1-pp2`; no production code changes the host process or thread locale.

The trusted C++ caller may supply `ScriptContext::output_bounds`, an explicit
finite envelope used only for output validation. Lua cannot read or replace
this envelope. It must enclose the requested rectangle and its coordinates
must remain within +/-1e9 grid units. This permits native covering-square
algorithms to cover a non-square requested region without changing the
script-visible rectangle. The adapter derives the minimal appropriate
envelope from the declared domain algorithm; it does not accept output
bounds from script code or parameters. With no explicit envelope, the
original guard of two resolution units around each requested bound applies.
Points outside the selected envelope fail atomically. Conversion into the
slicer's scaled coordinate type, snapping and clipping remain adapter duties.

The `ctx`, `ctx.params` and `out` interfaces are empty Lua proxy tables
with inaccessible host storage and rejecting `__newindex` metamethods.
The VM cannot access the underlying C++ pointers. No `_G`, `rawset`,
`setmetatable`, `getmetatable`, `pcall`, `xpcall`, `load`, `io`,
`os`, `package`, `require`, `debug`, `coroutine`, `string`
library, `table` library, random number generation or dynamic library
registration is present. No full standard libraries are linked or opened.

The host input supplies increasing ASCII parameter names and a validated finite
domain; no ambient clock, locale, process, filesystem, networking or environment
information enters a VM. Each VM uses explicit hash seed `0x50500551`.
Math transcendental results are reproducible on a fixed implementation/build;
**bit-for-bit cross-platform floating point equivalence is not promised**.
The fill adapter validates representability before conversion to the accepted
scaled coordinate type and removes consecutive points collapsed by snapping.

## Independent resource limits

Default ceilings, adjustable only by trusted host code:

| Budget | Default | Enforcement |
|---|---:|---|
| Source | 64 KiB | Bounded preparse validation, `luaL_loadbufferx(..., "t")` |
| VM retained allocation | 8 MiB | Custom Lua allocator, alignment/header and retained-capacity accounting |
| Lua VM instructions | 4,000,000 | Count hook, terminal error at exact budget |
| Hook/cancellation interval | 128 VM instructions | Adaptive count hook and atomic cancellation |
| Host native work | 300,000 units | Charged on all exposed host operations; vector-copy work charged |
| Emitted points | 100,000 | Reject beyond quota; no partial successful results |
| Output allocated bytes | 2 MiB | Bounded vector reserve, separate from Lua allocator |
| Diagnostic | 255 bytes | Truncation into fixed 256-byte buffer, without user `tostring` |

The VM memory ceiling accounts for alignment-safe host allocation headers, and
shrink-without-reallocation retains its full previously reserved charge.
Allocation failures do not alter the original pointer/accounting. VM state
destruction is checked for zero retained allocations and live blocks.

The optional fifth argument is a trusted host-only `ScriptCancellation` binding:
a borrowed opaque user pointer and a bounded, nonblocking `noexcept` polling
function. It lets the fill adapter read the live print cancellation state
without a watcher thread or a stale copied flag. Both this poll and the
existing optional atomic flag are checked before state creation, between
protected stages, at instruction hooks and on native operations. Lua receives
neither the pointer nor the callback. The caller keeps the binding alive until
the synchronous call returns.

Lua instruction hooks cannot preempt arbitrary native code. The allowlisted
native operations above are bounded, check cancellation, and charge work.
There are no arbitrary script-defined native C callbacks or long host loops.
**Hard real-time/process-level preemption is not provided**; a subprocess is
needed if future APIs require noncooperative native code.

## Protected Lua/C++ boundaries

Source loading uses text-only `luaL_loadbufferx`. Setup, top-level
initialization and `generate` invocation run inside protected Lua calls.
All callbacks capable of `lua_error` contain only trivially destructible
automatic variables; host container allocation exceptions are caught and
unwound before invoking Lua error propagation. The executable core is compiled
as C, not C++.

The return result contains a structured error category, phase, Lua status,
bounded diagnostic, output points and execution/cleanup statistics. On every
error, points are cleared before return. Script error objects are never
converted using script-defined metamethods. ASCII control bytes, including
embedded NUL, escape and newlines, are replaced with spaces before a diagnostic
is returned, so an error cannot truncate or repaint a command-line diagnostic.

Package identity, schema validation, explicit installation, immutable slice
snapshots and selection belong to `PatternRegistry`. Clipping, perimeter
constraints, scaled coordinates and extrusion remain slicer responsibilities.
A successful runtime result establishes bounded execution and valid raw
coordinates; it does not establish complete surface coverage, printable bead
width, mechanical strength or manufacturing acceptance. Those require downstream
analysis and, where relevant, physical qualification.

## Verification

The production host is the same source used by the narrow Windows/Linux
static imported-target security harness and `tests/libslic3r` Catch2
regressions. CI gates include allocator fault injection, instruction and
native-work exhaustion, unsafe-name absence, immutable bindings, output
quotas, finite-coordinate validation, diagnostic bounds, asynchronous
cancellation, repeated determinism and eight concurrent VMs. Layer-context
tests cover all supported roles, invalid/nonfinite physical metadata before
VM creation, immutable metadata, explicit-seed reproducibility and strict
host-only covering envelopes. Unaligned instruction-hook intervals are
checked to stop at the terminal budget and discard previously emitted points.
The standalone `scripts/planepath/registry-tests` harness additionally compiles
the production registry, resolves every embedded default, invokes the same
runtime, checks repeated raw path bytes on that build, and exercises package
identity, persistence rollback and concurrent immutable snapshots. The separate
locale-policy process varies actual per-thread numeric/collation locales,
checks unchanged path bytes, requires coercion failures to discard all points,
and runs independent workers under different locales. Qualification enables
`PLANEPATH_REQUIRE_LOCALE_VARIATION` so missing locale fixtures cannot silently
stand in for locale-independence evidence. Exact commit
and run evidence are required for platform, sanitizer and packaged-artifact
qualification; passing a geometry test alone does not qualify a printed part.
