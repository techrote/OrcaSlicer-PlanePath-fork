# Moore - closed Hilbert loop

Four side/2 Hilbert traversals have endpoints on facing quadrant edges. Their unit joins and final unit closing edge form a Hamiltonian cycle on an even square grid. The only repeated coordinate is the final return to the first point. Point count is side squared plus one. A quarter-turn parameter moves the seam and orientation deterministically. Surface clipping can open the loop and create travel; it does not promise a closed printed path. The signed-axis recurrence and quadrant arrangement are original implementations of the mathematical construction.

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
