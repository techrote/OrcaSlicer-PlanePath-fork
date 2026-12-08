# Chirped ribbon

The phase is quadratic in local x, so its derivative changes linearly between two positive spatial frequencies. The second-derivative bound includes both maximum frequency squared and the frequency gradient; this controls linear-chord error at the requested resolution. The pattern offers a continuous directional transition without changing row count or introducing phase discontinuities.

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
