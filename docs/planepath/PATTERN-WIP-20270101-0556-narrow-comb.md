# Native narrow solid-infill threshold gap (2027-01-01)

Status: **bounded negative result; do not claim a positive substitution witness or physical-print qualification**. Keep this report with the next substantive source change, not a separate full CI dispatch.

Exact portable #29 `c527fb7e986c23eda4f0ff684702dc73e58f5cab`, merge source `0e0a323708d1e6f3c64e91ea40f1174587cd2014`, artifact 18382024385, workflow 53085978266. Portable ZIP SHA256 051880dc1c2ee72e1a28517972c5bca40b1e21ec206d5a445e37873618e3232f. All 4574 staged files had been verified before the experiment. Headless DevRig slicing, exit 0 for eight jobs; no printer, foreground or stock profile edits.

The native `src/libslic3r/Fill/Fill.cpp` uses an opening of one fill spacing on non-line-pattern expolygons; a wholly narrow region is changed to native ConcentricInternal and partially narrow regions are split. The branch is distinct from selecting a pattern in a process profile. The question was whether a narrow finger retains actual script deposition or reaches that substitution, not whether a metadata field changes.

## Fixture and comparison

Each fixture consists of a 26 x 6 mm connected base and fingers extending 20 mm from the base, 2.4 mm thick. The base retains a 26 mm x 26 mm bounding envelope. Finger ROI excludes the first 2 mm of the join (local y >= -5 mm). The helper imports the existing stepped coupon generator, validates exact mesh triangle connectivity and rigid transform against each exported 3MF, applies declared tool offset, and accepts only absolute XY/relative E native commands. It decodes directed I/J arcs using <=0.05 mm chords, samples midpoint centerlines, and hashes positive role commands by layer. Centerline sample counts are not extrusion coverage or proof of physical manufacturing quality.

Use detached Bambu Lab X1 Carbon 0.4 / Bambu PLA Basic test profiles; process 0.2 mm, 100% infill, two top/bottom shells, classic walls, seeded ribbon top, Hilbert bottom, chevron-meander internal solid, same script pins as the previous paired perforated report. Two walls except single fixture. Each pair uses separate fresh datadirs, exact matching inputs apart from `detect_narrow_internal_solid_infill` 1 vs 0; both values preserved in exported project settings. No full build or route replay.

| Fixture | nominal finger widths mm | Positive role commands per run | Role/layer hashes equal | Sampled centerline points/run outside |
|---|---|---:|---:|---:|
| coarse | 2/4/6/8 | 12,012 | 46/46 | 0/330,563 |
| fine | 2.5/3/3.5/7 | 10,095 | 36/36 | 0/275,401 |
| micro | 2/2.25/2.5/3.5 | 5,929 | 46/46 | 0/204,910 |
| single | 1.5/1.75/2/3 | 7,380 | 36/36 | 0/184,089 |

All 164 positive role-layer command hashes matched across each paired ON/OFF comparison. Native internal solid occurred on ten layers in every fixture. On each internal layer coarse emitted 937 positive commands including 8 arcs and 912.80 mm centerline; fine 790 including 8 arcs and 700.24 mm; micro 441 including 3 arcs and 372.33 mm; single 606 including 8 arcs and 522.13 mm. In the fine fixture all fingers carried internal solid material: 24.84,47.88,70.82,229.96 mm respectively per layer. In micro 2.0 and 2.25mm fingers did not carry sampled internal solid; in coarse the 2 mm finger did not, and in single the 1.5 mm finger did not. The threshold transition is likely dominated by wall/gap treatment on this fixture family; this does not establish that the geometric narrow detector itself fired or failed. Keep the existing substitution implementation; a future positive control should deliberately produce a narrow internal **expolygon** after perimeter subtraction (or inspect native surface classification), rather than widening this exhaustive coupon sweep.

Full G-code SHA256 (difference expected from configuration metadata; positive role/layer path commands equal):
- coarse ON b942a131bebdbc103ff3301340f75feed07a4fa1441bd02e5eb590ddf84579fa OFF c3389bf9cead2902a25dd67b51fbd6a50195634ba0d02462a7709bd1ce58d8a6
- fine ON 64223ece02263e9cf77af1463ac8aa22b20abcdfff5a97d0ea38d59ddd3afbf4 OFF bdfb7eced2938d2daccbb4a3ebfca945f9ae6c4b1aed062c0fd95d5d22cc632c
- micro ON 2fa7457565528155e2d8ca2f392d7924fbd91cda79666e8b404e08a71997ff3b OFF 94681a4b01adabd62cb3e2669f6bb934c3a2e0ed3109e094fc3fbdc5b7e7ad5d
- single ON 7246b1178a277ea77d8d4134d37a769dbea3325458b7457f5e3b64b36d8511c6 OFF 5b9a2b84b63a822635eaaf8bc06421742ba239d4e791f4488cdeb04da8fa8bd2

Reproduce with `python scripts/planepath/pattern-tests/measure_narrow_comb.py --fixture fine generate comb.stl`, slice both ordinary profiles headless and export the project plus G-code, then substitute `measure comb.3mf plate_1.gcode` for `generate comb.stl`. Compare role layer hashes/metrics, not entire file hashes. No files or profiles are installed by this helper.

