# Edge-biased continuous raster

The row map is y/H = t + bias sin(2 pi t)/(2 pi). Its derivative is 1 + bias cos(2 pi t), bounded below by 0.4 under the schema, so order cannot reverse. Total row count remains unchanged. Local spacing deliberately varies; widened lanes can reduce bead coverage. This is an experimental geometric distribution for comparison, with no structural-strength or fully dense-fill claim.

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
