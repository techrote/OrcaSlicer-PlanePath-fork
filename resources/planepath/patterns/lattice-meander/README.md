# Two-row lattice meander

Each two-row strip is visited by a vertical serpentine through an odd number of columns. That odd parity places its exit on the upper corner, one unit from the next strip's entry. Alternating strip direction gives a Hamiltonian path over the rectangular lattice. The cover has an odd column count and an even row count, expanding each requested nondegenerate bound by less than two cells within the declared guard. This is an original finite construction with a high turn density; acceleration and print quality require separate evaluation.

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
