# PlanePath Pattern Lab - 2027-01-01 04:56 — perforated web

## Scope and exact source

Live #29 draft mergeable, `c527fb7e986c23eda4f0ff684702dc73e58f5cab`. Exact full Windows CI 53085978266 in progress at observation; five other exact workflows success. Used the retained *predecessor* Windows package from workflow 53081650947 artifact 18381380131, synthetic merge `0b405e1eddf4bc18b469349818fd4bce985ab24a`, tree `26e4e624298b2e1c6b59e806c616c3049870c2ea`, ZIP SHA256 `91f7e23c9550892989bb1cb576617075cf2da01cc3e119f93bdec39c3e1d6a7a` (258,718,201 bytes). Latest difference only source oracles/journals, as established by earlier integration SHA comparison. Reused extracted portable, no additional full build. This is not exact current-head Windows artifact qualification. Two hidden offline ordinary CLI runs, isolated datadirs, both exit zero/no stderr, no owner profile/printer changes, no GUI, no actual print.

## Fixture and controls

26x26x2.4 mm prism: 2 mm grid with three *separate* through-holes (8x8, 8x8, 14x8) and nominal 2x8 and 14x2 mm connecting webs. 109 occupied 2 mm grid cells = 436 mm2. This deliberately stresses script-vs-stock clipping and path fragmentation simultaneously, rather than repeating the prior orientation sweep, single annulus, disconnected islands or L notch. Mesh 32,484 bytes, SHA256 `e695a9ce07d992fb6fe42c89d8962077926ce083af28f24e687821d53a25deaa`. The generator reuses the already committed stepped-coupon helper (`c9cd1fbb201457a26d03beb947b50a77604a375d` Git blob) for triangulation; its opaque STL comment retains the earlier orientation label, not its geometry.

Detached Bambu X1 Carbon 0.4 and Bambu PLA stock profiles, separate custom user process 0.20 mm, 2 walls, 2 top and bottom shell layers, 100% sparse request, ordinary narrow-substitution enabled (1). No claim it actually took effect. Bottom Hilbert and internal chevron both retain their existing exact script bindings in both arms. Script top seeded-ribbon `org.planepath.seeded-ribbon@1.0.0#720bef75cebf0a6caee1bc1132dfc9ba67bbc73ff0ee794dced1d6d36bd64854` seed1729 amplitude0.23 wavelength7.5 layer_shift0.125, stock top monotonicline. Both input process JSON objects AND native exported project config differ by **one key only**, `top_surface_pattern`; the inactive script pin remains metadata in stock. Exported mesh triangle multiset exactly matches authored fixture in both projects, identical identity XY rigid transform centered (128,128), declared tool offset +0,+2 mm; analyzer inverse-transforms commanded coordinates using metadata and not fitted path extents.

The final-top Z=2.4 comparison covers positive relative-E moving centerlines for top, inner/outer walls and gap fill plus sampled constant-width swept capsules (top/outer widths 0.42 mm). Native emitted outer wall 16 positive movements, 215.2 mm both; no Inner/Gap role emitted on this final top. Oracle includes a crossing-line control with endpoints in material and samples in the hole. Directed I/J G2/G3 arc segmentation uses <=0.05 mm arc-length chords, additional <=0.025 mm centerline samples, sampled capsule union at [0.1,0.2] mm grid pitch.

## Actual native final-top comparison

| Metric | native monotonicline | native seeded-ribbon |
|---|---:|---:|
| Positive top XY motions | 202 | 761 |
| Positive I/J arcs | 0 | 670 |
| Positive top path, approx mm | 969.473 | 876.845 |
| Nonpositive XY while Top role active, approx mm | 162.876 | 1205.676 |
| Positive centerline samples, all four measured top roles | 47679 | 61983 |
| Sampled centerline outside model (all measured roles) | 0 | 0 |
| Nominal swept area in each hole / outside, mm2 (both grids) | 0 / 0 | 0 / 0 |
| Nominal top-only coverage @0.1 mm | 91.188% | 82.411% |
| Nominal total coverage @0.1 mm | 99.963% | 99.287% |
| Nominal 2x8 web total @0.1 mm | 100% | 98.625% |
| Nominal 14x2 web total @0.1 mm | 100% | 98.643% |
| Nominal top-only web coverage @0.1 mm, first/second | 82.375 / 83.321% | 64.375 / 65.857% |
| Nominal total coverage @0.2 mm | 99.982% | 99.560% |
| Nominal web totals @0.2 mm, first/second | 100 / 100% | 99.250 / 99.286% |

The curve script provides no universal speed or coverage advantage. On this one fixture it reduces positive top path length 9.56% but increases nonpositive role travel 7.40x and slightly reduces nominal total web coverage; both tested nominal raster pitches agree on direction. Recommend stock monotonicline for these narrow webs unless the curved visible finish is specifically wanted and the actual native Preview is acceptable.

| case | 3MF SHA256 | G-code SHA256 | top literal motion SHA256 |
|---|---|---|---|
| stock | 845039cb2d9ec0aec54c2617468b662d56d3914b8d2b830b32f2c29577240277 | 954e2318179a80e8967a53d4561c204bfe692c194cb9324eb7b3a76ed425b334 | b177750d69a3b0b1e007f5af45e844cf6461a9ed715709521bacdb193ca33ca8 |
| script | 82ebcff08f7313746c6e403faa4a8beab304665822735f0f89270eb535783bd6 | dca2b39ff3cb6ea12c4c6d70f3f16861653ff765b59ad60a0f443e4672658d0a | 3f7201927c419534e4c4366498760538a289b24cec0aa03f3eee8c4c9a37d217 |

## Reproduction and limits

Use `python scripts/planepath/pattern-tests/measure_perforated_web.py generate perforated.stl`, compatible detached machine/filament and process settings above. Ensure normal narrow substitution, alter only top_surface_pattern from monotonicline to scriptedplanepath, keep identical pinned metadata. Native CLI: `--datadir <private> --load-settings <machine;user-process> --load-filaments <PLA> --arrange 1 --slice 0 --export-3mf perforated.3mf --outputdir <fresh> perforated.stl`. Run `python scripts/planepath/pattern-tests/measure_perforated_web.py measure <export.3mf> <plate_1.gcode> --step 0.1` and `--step 0.2`. Script uses existing fixed 26x26 grid/rigid-transform helper functions and explicitly supplies new cell mask to them.

Nominal samples, not exact analytic crossing proof, extrusion volume, actual bead shape, throughput, adhesion, bridging, printed strength or any actual printing claim. Nonpositive XY travel is limited to motion while Top surface feature code active; not complete machine travel or runtime. No general conclusion on all curves, orientations or sparse patterns. Continue printing workflow qualification before changing shared ABI/planner or defaults. Private generated model/G-code/projects retained, no publication or printer actuation; only oracle/journal proposed. Current exact source full CI still pending; defer this source-only manifest to avoid redundant full build.
