# Peano - ternary meander

A 3 by 3 column serpentine is substituted recursively. Odd child rows reflect the local x axis; odd child columns reflect y. Each child covers a disjoint sub-square. Its diagonal entry/exit corners make every join exactly one grid unit, so induction proves uniqueness and continuity. The covering side is the smallest power of three at least the requested span plus one, with minimum three; output count is side squared. Transposition changes direction without changing the point set. The start is the lower-left lattice site and the end is the upper-right. This implementation is original; Peano is a mathematical family name, not copied source.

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
