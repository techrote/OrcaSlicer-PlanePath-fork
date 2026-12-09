# Diagonal boundary zigzag

Chord equations are x+y=d. The increment in d is at most square-root two, giving a normal separation at most one local unit. Alternating traversal connects neighboring chord endpoints on the local rectangle boundary. Optional layer mirroring uses the explicit layer index and makes no printer-state change. Boundary connectors are part of the source geometry and may be removed or fragmented by Orca's printable-region clipping.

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
