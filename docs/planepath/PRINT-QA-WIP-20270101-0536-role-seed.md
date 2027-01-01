# PlanePath Print QA WIP - 2027-01-01 05:36 lane

## Exact candidate, actual native workflow

PR #29 was independently observed draft and mergeable at `c527fb7e986c23eda4f0ff684702dc73e58f5cab`. Reused the already integrity-verified current Windows portable from full CI run 53085978266, attempt 1, artifact 18382024385, ZIP 258,718,202 bytes SHA-256 `051880dc1c2ee72e1a28517972c5bca40b1e21ec206d5a445e37873618e3232f`. Packaged synthetic merge source `0e0a323708d1e6f3c64e91ea40f1174587cd2014`, tree `79f78c1115aa4eb29799ca701013a01e18d84ae6`, source-equivalent to PR head as verified by integration lane; manifest records Lua 5.5.1-pp2. Local production OrcaSlicer.dll SHA-256 `541d8fb68e9e1e5ddf42e87cdec2de12c35a2ef73b39cf864caa5e23ecbd04bdf`. No duplicate archive/download or build, no foreground input.

New practical witness: can a user choose a different decorative top script seed without affecting the bottom and internal print, and persist the new seed through project reopening? Imported the bundled geometry-only rectangle-tile.3mf (36 x 28 x 2.4mm, SHA-256 `6a6f0168737715581f76ca6dd0c26cac9922894301b1009e388a9374c15678aa`). Reused prior detached Bambu X1 Carbon 0.4 nozzle and PLA Basic stock machine/filament profiles (not owner profile, no physical machine), ordinary narrow-solid handling=1, 0.2mm layer height, independently named user process. Only input process name and top_surface_script_params differ between A and B. Bottom Hilbert, internal chevron-meander, top seeded-ribbon all retain exact version-1.0.0 manifest pins; top amplitude 0.23, wavelength 7.5, layer_shift 0.125 unchanged; A seed 1729, B seed 1730. First slice and independent altered slice each had a fresh private data/output directory. B reopened with B's private data directory and no overriding settings.

Commands (illustrative path variables; actual native executable, hidden CLI):
```
orca-slicer.exe --datadir <fresh> --load-settings "<detached-machine>;<unique-user-process>" --load-filaments <PLA> --arrange 1 --slice 0 --export-3mf tile.3mf --outputdir <fresh> rectangle-tile.3mf
orca-slicer.exe --datadir <B-data> --slice 0 --export-3mf tile-b-reopen.3mf --outputdir <fresh> tile-b.3mf
```
All three exit 0, elapsed 0.921/0.828/1.386 seconds. No printing, hardware configuration, or printer connection.

## Independent native G-code proof

`scripts/planepath/pattern-tests/compare_role_seed.py` takes six files (project/G-code of A, B, B-reopen). It follows the declared 3MF component path to the external mesh and compares actual mesh/triangle/placement identity, compares configuration pins and JSON, then fingerprints positive movement extrusion by feature using Z-layer, opcode, start and end XY, I/J/R and relative E. Absolute XY and relative E required. Includes separate literal role-motion command hashes and one in-memory coordinate perturbation control. Initial analysis wrongly looked only for embedded mesh in 3D/3dmodel.model; corrected by following actual component reference. No changes to native files or G-code.

All three exported geometry+placement digests identical `8ffe04a2568ad7bd121b7e54c3fb172e0c6f6cfbab2300a81f223906d4bf005f`. All exact script pins match across arms. B and B reopen preserve seed 1730; replacing only that value with 1729 reproduces the A role settings exactly.

| Feature | A positive XY / arcs | B positive XY / arcs | A/B geometry | B reopen |
|---|---:|---:|---|---|
| Bottom surface | 3389 / 0 | 3389 / 0 | identical | identical |
| Internal solid infill | 21700 / 100 | 21700 / 100 | identical | identical |
| Top surface | 1968 / 1919 | 1928 / 1874 | different | identical |

A/B exact literal non-top role-motion hashes: bottom `dee5af8c528781896fdc6e4a542582b041a8a2c18674120468f0b0672b42ccd9` over 3748 commands; internal `08c288615b563a6198103bd5bbdb7d662ad3edea9a98adfeed4ba56d6b5858e0` over 23950 commands. Top A `fbd8291d589e571f5d146faaa658b4f58c146bb2abf343de18149ba315aee16f` (2204 role commands) versus B `fb5afab692c9a20cee781346c86959f04267ff148fb99f411592f662a027263e` (2164). All 29862 literal role-motion commands in B match B reopen feature-wise exactly. Whole files intentionally not equal. Positive geometry signatures for bottom `f86d897bed0dd1bd647da871076b3c6223c028da6582ec0252d30b1ef0c27132` and internal `8fa69f88de75a560628a9a74cf9583d1c630a179f3a5565ab7e6235197ad9631` identical; top differs `a7b1023b228d1e5d03320b29ba2b29492f3cab968cf34c64991c26574e9ec0be` to `97c14a96bbfdf27474e5477ffe50489d1aae9f67843a851f40fb360b89c3d8ec`. In-memory altered first top extrusion endpoint by 0.125 mm and confirmed different signature. This establishes the effective top seed changes the actual emitted sliced path while the tested two other contexts remain unchanged, and the altered project reopens repeatably.

| Output | Bytes | SHA-256 |
|---|---:|---|
| A project | 253531 | b852b118318611a377b6e9ed1ecfb02b4776bcd43613f4833cad0e844e3bc9c6 |
| A G-code | 916586 | 7066b1aa11a0d3cc63a4209c6270303d1f99a487ffff36b9dda72cdf0ad93c88 |
| B project | 252800 | c7826e234a39284784a15bc03a7e009893857f54f71da170cd13cf7f1e6a44bc |
| B G-code | 914738 | 6e3664d21c1aaf70c0a37cdf28a0802eeb96412b83d0333cd522909025063375 |
| B reopen project | 263664 | 933ce71f7f275bf60e213818bacffd29df2284e9e0c042f7a228e92cd6d9bb6a |
| B reopen G-code | 953735 | de9222f8432086a8fbcf5ab333386f7d1590db201a2318bc9af419e0f984bb85 |

## User preparation guidance and limits

In the ordinary GUI, select Scripted PlanePath in the **top surface** context, keep the bottom/internal selections independently pinned, choose a new explicit seed for seeded-ribbon with otherwise identical parameters. Slice, inspect the actual Preview, save as a distinct user process/project and reopen. Expect a deterministic different top ribbon, not a guarantee of better coverage, strength or appearance. A geometry-only model contains no script selection; the saved project stores package bindings/parameters and requires the matching installed package. Do not mistake geometry/role identity for whole G-code equality or printed performance.

Exact current-head CLI proof, not ordinary GUI qualification: foreground authorization absent at this wake. Full GUI Prepare/STEP import/Strength/Browse/native Preview/export/reopen and applicable user acceptance remain the admission gates. No physical print, upstream merge, release, or repo write; this source-only oracle/journal is intended for a later substantive integration commit rather than retriggering full build by itself.
