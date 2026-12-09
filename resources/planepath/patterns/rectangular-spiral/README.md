# Rectangular inward spiral

The spiral contracts each rectangular lane by its pitch and keeps the closing edge open so the next lane remains part of the same source path. A final zero-width or zero-height strip is traversed once; a positive-width or positive-height remnant retains its distinct sides. Exact consecutive duplicates are removed before emission. Mirroring reverses winding. Pitch above one deliberately lowers geometric coverage and must be evaluated as a decorative spacing choice; it is not a claim of fully dense fill.

Version 1.0.1 corrects a terminal-strip reversal in 1.0.0. The historical 24 × 16, pitch-one raw sample had length 432 grid units because its tail `(7,8) → (16,8) → (8,8)` retraced eight units. The corrected path ends at `(16,8)` with length 424 and the same centerline set. That old excess length is a defect, not a continuity or coverage benefit. The package version and exact source identity both change, so an old pinned project cannot silently select the correction.

## Execution and interpretation

Coordinates are fill-aligned, density-adjusted local grid units. Orca owns rotation,
printable-region clipping, holes, perimeters, flow, extrusion and final G-code.
The script emits one continuous source path; native clipping can split that path
into fragments and introduce travel. Parameter changes are explicit and included
in reproducible invocation identity. The runtime's independent instruction,
memory, native-work, coordinate and output ceilings remain authoritative; no
script silently lowers resolution or changes a requested parameter to avoid a
limit. These are geometric toolpaths, not printed-strength or manufacturing
acceptance evidence.
