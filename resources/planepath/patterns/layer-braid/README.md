# Layer braid

Each row receives an independently specified phase increment and every layer receives the same explicit phase advance. The amplitude maximum is lower than Sine ribbon's so opposing adjacent displacements cannot exchange row order. There is no hidden clock or mutable state. The layer index changes geometry deterministically; it does not certify bonding, load transfer or strength between layers.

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
