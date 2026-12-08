# Directional fan meander

Each lane is a straight chord with endpoint offsets plus/minus H spread t(1-t). Across the rectangle its row derivative is at least H(1-spread), so lanes cannot intersect under the schema. Boundary connectors keep one source path. The varying direction and spacing are useful geometry experiments; neither greater strength nor uniform volumetric fill is inferred.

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
