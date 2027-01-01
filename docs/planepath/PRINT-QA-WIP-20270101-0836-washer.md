# PlanePath Print QA — 2027-01-01 08:36 UTC

## Exact source and scope

PR #29 head `03804463c733097346dd9e756f987bdf78222934` remains draft/mergeable; all six applicable hosted workflows succeeded (full run 53100365968). Prior independently verified retained artifact 18386461575, actual compiled source `bf2f4ca282f4f3306e7d8c02b1b51c0b6a8be33e` zero diff with PR head, tree `5f2a35cc1468e006faa5fb40d4c19d8593b1107b`. Retained package used without download or rebuild. Exact geometry-only bundled annular-washer.3mf (SHA256 `6831b474530f80fdcfef7f0343e9b9e168412ab0bc63be1e02dd754409dda864`) imported directly in real production Windows CLI, preserving automatic planar arrangement. The prior custom mixed fixture shares this washer geometry and its role paths; this pass is distinct in its analytic whole-directed-path radial clipping oracle, not a claim of a new geometry or runtime change. Reused independent detached Bambu X1 Carbon 0.4 nozzle and PLA settings with ordinary narrow handling enabled. User process has independently named identity. No owner settings, no foreground takeover, shared GPU lease acquired for native slices, no hardware connection/print.

Initial CLI `--datadir <private> --load-settings <machine;user-process> --load-filaments <PLA> --arrange 1 --slice 0 --export-3mf washer.3mf --outputdir <fresh> annular-washer.3mf`; reopen same datadir, no settings override, `--slice 0 --export-3mf washer.3mf --outputdir <second-fresh> <first>/washer.3mf`. Both exited 0. The mesh is a 64-segment annular polygon, 44 mm OD, 18 mm ID, 2.4 mm height, 256 vertices, 512 triangles. The mesh/placement digest `c11de0f3b723ccc1146eb1f9440a3ec7befb5f1900961b2c340a16df51246716` and independently verified setup retain the exact rotated planar placement. Programmed tool offset (0,2) mm gives commanded center (128,126), not physical (128,128). Three role selections/pins and top seed 1729 preserved exactly.

## Independent radial extrema

New `scripts/planepath/pattern-tests/measure_washer_coupon.py` imports prior exact helper `compare_role_seed.py` to parse physical positive relative-E motions from role-marked native G-code. It independently verifies two concentric regular 64-gons at both heights and rigid arrangement. Conservatively tests every segment/arc against inner circumscribed radius 9 mm and outer inscribed radius 21.9735000365 mm (0.02 mm numerical tolerance). Straight segment nearest point and both endpoints; for I/J directed arcs analytic nearest/farthest radial solutions included only on the actual signed sweep. Not a sparse polyline approximation nor endpoints-only check. Five synthetic controls include line crossing hole, directed arc entering hole vs opposite directed arc valid, exterior and normal contained line.

| Role | Positive XY motions | Arcs | Min radius mm | Max radius mm | Out-of-domain |
|---|---:|---:|---:|---:|---:|
| Bottom | 4050 | 0 | 10.231458 | 20.755979 | 0 |
| Internal solid | 26030 | 720 | 9.966867 | 21.020757 | 0 |
| Top | 2142 | 2080 | 9.481825 | 21.506099 | 0 |

32,222 positive XY motions, 2,800 directed arcs and 41,638 literal role motion commands. Both arms exactly repeat role geometry and commands, all three package bindings and mesh pose. Minimum clearance to the conservative domain exceeds numerical tolerance (0.4818 mm inside, 0.4674 mm outside for top). The oracle concerns extrusion centerlines, not area coverage or physical print. Whole G-code and 3MF differ.

| Output | SHA256 |
|---|---|
| initial project | f10ba1f1ff01086960bd270a4005535d72fec5f0d959035027585547b924f7fb |
| initial G-code | 9b7418fc71e63a122c14af0125965601e800d152d5a8bc2bcf0fe7c08e3ae031 |
| reopened project | 5d41a364e2ddde54f84b37c7435efce386a32a701e117f6f4134d52196cae3b1 |
| reopened G-code | a6050291f139df334e12dc61f019f61a2b51cac75f4bc41936d38ce5cb636e86 |

Reproduction: `python scripts/planepath/pattern-tests/measure_washer_coupon.py <isolated-root>`, where slice/reopen contain washer.3mf and plate_1.gcode. GUI Prepare/STEP/Strength/Browse/slice/Preview/export/reopen still pending, no exclusive foreground authorization. No new runtime change, PR promotion, merge, upstream reconciliation, or physical print. Hold source-only QA witness for the next substantive source checkpoint rather than trigger another costly full CI.
