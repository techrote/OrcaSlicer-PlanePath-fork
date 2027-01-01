# Bounded clipping for programmable source paths

The Lua budgets end when raw generation returns. Polygon intersection and source
order restoration also need host limits: a path with many hole fragments can
otherwise spend source-points × fragments work in nearest-segment searches, and
a first-occurrence coordinate map cannot distinguish repeated source visits.

`clip_ordered_script_paths` retains directed source-segment order before any
intersection. A bounded AABB tree examines every conservatively overlapping
boundary edge, including holes. A clear segment has no boundary-box candidate:
exact NonZero winding classifies it as wholly inside or outside, and adjacent
clear segments may reuse the classification across their shared source vertex.
Any boundary-box candidate retains the existing native integer polygon
intersection, including crossings, point contacts and rounding semantics.
Each segment's fragments are oriented and ordered using integer coordinates.
No nearest-source search or first-occurrence vertex map is involved. Repeated
coordinates, transverse crossings and retraced segments keep their original
occurrence order and multiplicity.

Fragments join only across adjacent source segments when both retain their exact
shared source vertex. Separate input paths remain separate. A clipped-out
excursion or a hole never gains a synthetic connector. The helper retains source
vertices at successful joins; it removes only the duplicated shared endpoint.

## Host limits

| Quantity | Default ceiling |
|---|---:|
| Source points across input paths | 100,000 |
| Fill boundary vertices, including holes | 8,192 |
| Spatial-index node/edge examinations + native fallback boundary passes | 33,554,432 |
| Returned points | 200,000 |
| Returned fragments | 100,000 |

The same numerical work cap charges every spatial-index node and leaf-edge
examination, including winding ray queries, and one complete boundary-vertex
pass before each native fallback. The one-time balanced index is bounded by the
existing boundary vertex ceiling and polled for cancellation during construction.
The cap is not a VM-instruction or wall-clock counter. It still bounds hostile
or pathologically complex boundary processing and can reject a request. No
all-pairs product is charged for interactions that demonstrably do not occur.
The separate boundary ceiling bounds the size of each uncancellable native
intersection call. Cancellation is polled per source segment, before and after
native work, and at intervals of 256 host-loop operations.

All geometry remains local until successful return. Resource exhaustion or an
unsupported geometric case throws `SlicingError`; a cancellation exception
propagates unchanged. The caller receives no partially clipped paths. Limits
never trigger lower resolution, discarded fragments, bridging or a fallback
pattern.

Both input and boundary coordinates must fit the actual vendored Clipper2
`MIN_COORD`/`MAX_COORD` constants, whose magnitude is
`INT64_MAX >> 2`. Representability as `coord_t` alone is insufficient.

## Unsupported boundary coincidence

A positive-length source segment exactly collinear with a fill boundary is
rejected with an explicit unsupported-case diagnostic in this iteration.
Point-only boundary contacts are accepted.

This restriction preserves a concrete native semantic distinction. For a
rectangle from (0,0) to (100,100), whole-path clipping of

```
(10,10) → (0,0) → (100,0) → (90,10)
```

keeps the 100-unit boundary run because of its neighboring source segments.
Clipping the segments independently drops that run. The helper rejects the
request instead of silently changing its extrusion path. This is a limitation of
the bounded clipping implementation, not a claim that the Lua is invalid or the
geometry cannot be printed.

Whole-open-path clipping can also collapse retraced occurrences. For a
source-ordered programmable path, the per-segment implementation deliberately
retains all requested visits. Imported ABI 1 packages must declare source-order preservation. The registry
rejects optimizable ordering for imported packages, and the fill adapter checks
that policy again before configuration. This also prevents a bounded clipped
result from entering unbounded native path optimization. Imported packages and
ordered built-ins use the bounded helper and retain its traversal order. Native
pattern clipping and the trusted optimizable built-in reference continue to use
their existing bulk path.

## Qualification

Focused tests cover closed paths, repeated vertices, retracing, crossings, holes,
direction reversal, boundary point contacts, the boundary-coincidence rejection,
native geometry parity for ordinary paths, input/work/output ceilings, atomic
failure, cancellation and the actual Clipper2 coordinate domain.

The focused probe uses the exact vendored Clipper2 engine. An adversarial sample
of 100,000 short integer paths found 49,219 paths without source or boundary
collinear overlap; their whole-path and per-segment clipped lengths matched.
This finite comparison supports the ordinary case; it does not prove equivalence
for every polygon or replace full slicer qualification.

Geometric checks do not establish printed strength or manufacturing acceptance.

## Historical pre-index focused helper measurements

The committed helper source at `2e0a12e39463d2e860a3eb6d6eeff154b7f129f6`
passed 52 focused checks in a standalone probe linked to the actual vendored
Clipper2 engine and TBB allocator. The probe uses storage-only Point/Polyline
adapters and a wrapper matching production `intersection_pl`; full Catch2 tests
use the real slicer types. The probe is not full FFF qualification.

Observed Linux GCC 14.2 `-O1` timings varied with the shared execution host:

| Source points | Boundary | Pair work | Observed elapsed time |
|---|---|---:|---:|
| 4,096 | Rectangle, 4 edges | 16,380 | 5–6 ms |
| 4,096 | Ring, 256 edges | 1,048,320 | 64–78 ms |
| 65,536 | Rectangle, 4 edges | 262,140 | 90–107 ms |
| 65,536 | Ring, 256 edges | 16,776,960 | 0.74–1.50 s |

The largest case returned 58,306 points in 103 fragments. Timings are observations,
not service-level or worst-case guarantees. Source and input work are capped
independently of these measured times.

An instrumented helper and vendored engine run also passed the focused checks
and all four sizes under AddressSanitizer and UndefinedBehaviorSanitizer.
LeakSanitizer could not run in the traced local environment; it is not reported
as passing. The retained [probe report](qualification/ordered-clip-probe-2e0a12e3.json)
records source hashes, compiler, exact counts and one measured run.

A separate default-limit adversarial case supplied exactly 100,000 source points
repeatedly crossing eight holes. The helper rejected expansion after 11,112
native calls, at 200,000 locally accumulated points and 100,000 fragments,
without replacing the caller's existing output. It completed this rejection in
120 ms uninstrumented and 1.14 s with ASan/UBSan on the measured host. This case
uses the real default ceilings, not artificially lowered test quotas.


## Dense boundary regression — 2027-01-01

The exact earlier candidate rejected a synthetic order-five Peano covering
square (59,049 source points) in a dense four-edge-shape contour with 4,096
collinear vertices and a four-edge hole, solely because its hypothetical
all-pairs product was 242,096,800. The indexed helper preserves the unchanged
33,554,432 charged-work cap and leaves the boundary/point/fragment limits
unchanged. It returned the exact independent analytic directed-axis oracle:
59,039 output points and four fragments (including hole clipping), using
500,587 charged units, six native calls, 59,029 whole-inside segments, 13 wholly
outside segments and seven winding classifications. In one isolated native
MSVC Release focused sample the candidate took 13 ms; that is not a full
slicer or model-specific duration. The same exact vendored Clipper2 engine
matched 1,200 additional short native open-segment cases. The original
100,000-point repeated eight-hole expansion still atomically rejects at
200,000 locally accumulated points, 100,000 fragments and 11,112 native calls.
The local probe uses storage-only Slic3r type adapters and a standard heap
allocator adapter rather than the production TBB allocator. Repository Catch2
regressions use real Slic3r types and await integrated CI. The owner's actual
high-triangle model and physical G-code/print were not examined or executed.
