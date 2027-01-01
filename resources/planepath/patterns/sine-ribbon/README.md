# Sine ribbon

Every row uses the same phase with a sine envelope across rows, so the upper and lower boundary rows remain straight. The amplitude limit avoids row crossings. Subdivision follows the analytic second-derivative chord-error bound M dx squared / 8; requested resolution is never silently coarsened to fit an output budget. Small requested tolerances fail explicitly when their count exceeds the host ceiling.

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
