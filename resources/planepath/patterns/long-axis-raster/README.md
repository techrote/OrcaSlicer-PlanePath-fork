# Long-axis raster

This rectangle-adaptive baseline emits two endpoints per row and connects successive rows at alternating ends. Automatic orientation puts long extrusion strokes along the larger local bound. Rows include both edges with pitch no greater than one grid unit. A requested zero-width extent receives a one-cell covering extent within the host's documented guard. This is continuous source geometry; holes and concavities may split it after native clipping.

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
