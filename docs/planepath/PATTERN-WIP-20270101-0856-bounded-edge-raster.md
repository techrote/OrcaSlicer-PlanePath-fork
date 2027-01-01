# Bounded-gap directional edge raster (2027-01-01)

Exact draft base: `03804463c733097346dd9e756f987bdf78222934`.
New package `org.planepath.bounded-edge-raster@1.0.0` is separately authored,
so every previously shipped script and manifest stays byte-identical. No
shared ABI, fill runtime, configuration, clipping, printer controls, legacy
project or native stock pattern change.

## Why this variant

The existing fixed-row edge-bias package intentionally widens some lanes.
This alternative explicitly compensates the row count for the maximum
derivative of its monotone distribution. It retains direction selection
(auto follows the larger fill-aligned extent; x/y force the direction) and
exact edge rows. For transverse H and bias b, N=ceil(H(1+abs(b))) intervals
give a raw centreline gap <=1 grid unit. It does not claim a maximum bead gap
after Orca clipping, complete swept coverage or better printed properties.
Dense regions become denser at the chosen bias; added length and compressed
lanes can increase material demand/overlap. The author must inspect actual
sliced preview and validate a specimen rather than assuming improved
manufacturing performance. The existing lower-stock biased path remains
selectable with its own unchanged identity.

## Actual production-host qualification

Cloud CPU with GCC/G++ 14.2.0. Verified the pinned official Lua archive
SHA-256 `1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce`
and applied the exact repository GC patch. CMake was unavailable on the
host, so the same 21 core C objects listed in `deps/Lua/CMakeLists.txt` were
compiled with `-std=c99 -O2 -DLUAI_MAXSTACK=32768 -DLUAI_MAXCCALLS=100
-Dl_strcoll=strcmp -DLUA_NOCVTN2S -DLUA_NOCVTS2N -fPIC -fno-fast-math
-ffp-contract=off` and archived statically. Compiled the unchanged actual
`ScriptRuntime.cpp` (SHA-256
`18e79a8801b50e46bfd2e9b66665892ec7ebee3361740b02723e424234d4d3e8`)
and `scripts/planepath/pattern-tests/main.cpp` (SHA-256
`1ab9ea51e10142f6007ff0dc793be08cd6db50e8586826f9decb21b6f8bd6f4b`)
with g++ C++17 -O2 -DNDEBUG and linked only that static Lua plus libm.

The extracted native Hilbert raw integer oracle passed 117 fixtures,
833,256 points. Whole FillPlanePath source SHA-256
`b16f4475884793602ce31e99c05f464c4b2ff07cb0aa86fbf56a98a91029e333`;
oracle excerpt SHA-256
`37c237ffa0c3fbd2ddceab22576269f3d486992c351d32f31f3a30b3cb64889a`.

The actual Lua geometry library matrix passed **276/276** cases (15
packages; 334 runtime invocations), including 75 explicit compensated
gap/axis/bias/size comparisons, translation, finite exact bound rows, path
simplicity, strict monotonicity, parity of alternating strokes, fixed-count
contrast, zero-bias exact sequence equality against Long-axis raster, and
atomic refusal of a 51,200-interval request. The default matched raw geometry
on the same 24x16 requested grid at bias -0.35:

| Raw metric | Existing edge-bias | Bounded-gap alternative |
|---|---:|---:|
| Rows incl. bounds | 17 | 23 |
| Maximum transverse gap | 1.341073375 | 0.978371850 |
| Minimum transverse gap | 0.658926625 | 0.476173605 |
| Centreline length | 424 | 568 |

The new path adds 33.96% length while narrowing the maximum transverse
gap by 27.05%; this is a geometry tradeoff, not a throughput or physical
quality improvement. Default 46 points, 1,152 actual VM instructions,
245 native-work count, sequence SHA-256
`246e4c518b6eae23a609b1ae3cf070b32ad90e723cf25786f40d834e20b5702c`.
Exact result matrix SHA-256
`75c923f96ea4bd80d8177c2a362f843a5de7f66b34b9d39ec4ed2fb7cf3abda1`.

The ordinary built-in CMake embedding uses sorted manifest glob discovery;
the new package obeys the same existing manifest/traits ABI. The registry
build, native polygon clipping/slicing, GUI preview, bundled Windows
evaluator and physical print were **not** run here. No public CI dispatched.
When the cumulative fork next builds, inspect ordinary actual preview
and nominal swept-width tradeoff; do not re-run the old annular/concave
coupons solely because this package was added.
