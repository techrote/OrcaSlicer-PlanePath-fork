# Rectangular inward spiral

The spiral contracts each rectangular lane by its pitch and keeps the closing edge open so the next lane remains part of the same source path. Exact consecutive duplicates at a final thin lane are removed before emission. Mirroring reverses winding. Pitch above one deliberately lowers geometric coverage and must be evaluated as a decorative spacing choice; it is not a claim of fully dense fill.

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
