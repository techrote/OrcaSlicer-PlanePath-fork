# Chevron meander

The source emits every triangular-wave corner exactly, plus both ends of each row. No smoothing or numerical curve approximation hides sharp turns. The array of corner abscissas is bounded before allocation. All rows remain distinct under the amplitude schema; actual corner speed and extrusion response remain Orca/printer decisions.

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
