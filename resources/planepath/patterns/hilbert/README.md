# Hilbert - native parity

This reference package emits the same unsmoothed raw lattice sequence as
`FillHilbertCurve` in `src/libslic3r/Fill/FillPlanePath.cpp`. The native source
credits Kevin Ryde's Math::PlanePath implementation. The Lua traversal is a
separate recursive implementation under OrcaSlicer's AGPL licence; no external
implementation text was imported.

The covering side is the smallest power of two at least
`max(max_x - min_x + 1, max_y - min_y + 1)`, with a minimum of two. All lattice
sites of the covering square are visited exactly once with unit-length steps.
The first point is the requested lower bound. The last point lies on the right
edge for odd covering orders and on the upper edge for even orders. This
alternation is intentional and matches Orca's existing infinite-Hilbert
orientation.

The requested rectangle may be smaller than the covering square. The host
authorizes that finite covering bound separately from the requested domain;
Orca clips the result against the actual surface, including holes. No script
may alter extrusion, perimeters, printer settings or G-code.

There are no parameters. More than 100,000 raw points is an explicit error; the
largest accepted covering side is 256 (65,536 points), subject to the runtime's
independent instruction and memory limits. A large or fragmented clipped
surface can still require travel. Raw continuity is not a claim about a printed
part's strength, complete bead coverage, or manufacturing acceptance.
