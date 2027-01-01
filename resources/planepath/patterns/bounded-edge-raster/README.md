# Bounded-gap edge raster

A separate versioned package, not a change to the original edge-biased raster.
Choose **auto**, **x** or **y** for long strokes. Auto follows the longer
fill-aligned rectangle dimension; ties select x. Negative bias compresses
lanes near the two transverse bounds; positive bias compresses the middle.

For clamped transverse grid size H and bias b, the original monotone map
is f(t) = t + b sin(2 pi t)/(2 pi). Since f'(t) lies between
1 - |b| and 1 + |b|, N = ceil(H (1 + |b|)) intervals give each adjacent
row gap at most H (1 + |b|)/N <= 1 grid unit (apart from floating-point
roundoff). Rows include both bounds exactly in local coordinates. At b=0
the geometry reduces to the existing long-axis raster. The count is checked
before emitting any points; exceeding a limit refuses the request rather
than relaxing the gap or bias.

This bound concerns transverse **raw centreline** spacing, not bead coverage,
extrusion volume or actual print strength. Compressed lanes can overfill;
the additional lanes increase length and turns compared with the original
fixed-count distribution. Orca still owns clipping, rotation, holes,
perimeters, flow and final G-code. Use the slice preview and actual swept
coverage to decide whether this is suitable for a specimen.

The original package ID, manifest, script and all existing project pins
remain unchanged. This new package retains ABI 1, one continuous source path,
typed parameters and the independently enforced runtime quotas.
