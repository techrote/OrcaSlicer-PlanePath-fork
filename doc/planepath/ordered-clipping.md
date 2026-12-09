# Bounded clipping for programmable source paths

The Lua budgets end when raw generation returns. Polygon intersection and source
order restoration also need host limits: a path with many hole fragments can
otherwise spend source-points × fragments work in nearest-segment searches, and
a first-occurrence coordinate map cannot distinguish repeated source visits.

`clip_ordered_script_paths` clips each directed source segment using the existing
native integer polygon intersection. Segment order is known before clipping;
each segment's fragments are oriented and ordered using integer coordinates.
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
| Source segments × boundary vertices | 33,554,432 |
| Returned points | 200,000 |
| Returned fragments | 100,000 |

The work product is checked without overflowing before native intersection
starts. It bounds repeated boundary processing; it is not a VM-instruction or
wall-clock counter. The separate boundary ceiling bounds the size of each
uncancellable native intersection call. Cancellation is polled before and after
every native call and at intervals of 256 host-loop operations.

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
retains all requested visits. Native pattern clipping and the trusted
optimizable built-in reference continue to use their existing bulk path.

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
