# PlanePath Print QA — 2027-01-01 07:36 UTC wake (delayed)

PR #29 head `03804463c733097346dd9e756f987bdf78222934` remains draft and mergeable, all six hosted workflows green. Actual compiled merge `bf2f4ca282f4f3306e7d8c02b1b51c0b6a8be33e`, zero source diff against PR head; tree `5f2a35cc1468e006faa5fb40d4c19d8593b1107b`. Full run 53100365968, Windows portable artifact 18386461575; one exact latest download on DevRig, 258719243 bytes SHA256 `8475ef1d15740ecdde5f80e9f55b4b4e2e3812cb0ae1f8b42700bf4f9625a0d0`. Independently extracted and checked every one of the 4574 listed files, exact size and SHA256, zero unexpected/missing before running. Manifest records Lua 5.5.1-pp2; actual `OrcaSlicer.dll` SHA256 `54269be93f209795575fd9043c77079570d02dba48c780fc8f11d0704206a1c1`. Existing older packages were not downloaded or extracted again.

## Exact current native legacy reopen

Reused a private copy of the preserved malformed 3MF, the original arm A from 02:36 QA, SHA256 `1a35f8fd8e0fc35d211001abc019335bca47bd0477fe8edda077a1e70ee76cd6`. It contains stock process identity with blank override/inheritance columns but explicitly selects three independent scripted roles/pins and authored top seed. Existing earlier archived evidence shows this same file silently reverted to three ordinary native patterns on reopen. Current test uses actual production Windows CLI in hidden isolated data/output directories, no owner profile, hardware connection or print dispatch. Ordinary custom and native-stock fixture controls from the earlier 04:17 qualification were copied, not regenerated. A separate negative copy alters only the final hexadecimal digit of the legacy top package SHA. No embedded or installed source changes.

For each case, use `orca-slicer.exe --datadir <isolated> --slice 0 --export-3mf <output-name>.3mf --outputdir <isolated-output> <copied-project>`. First and second legacy reopens exit 0 (1.321/1.207 seconds), custom 0 (1.380), stock 0 (1.053). A separate valid legacy diagnostic run exits 0 and captures the real native warning: `PlanePath: retained an explicit scripted project binding missing from preset override metadata; inspect other refreshed process settings.` Captured log hash `b2718ce7e2b4e096c8e3bcd13466b14f5b09b2913fbc3f32588231ab0c8eb4fb` (not published raw). The malformed package SHA returns exit -100 (Windows unsigned 4294967196) with explicit `Scripted PlanePath package is unresolved or changed` diagnostic and produces no sliced project or G-code. No fallback to native fill or silent acceptance.

All inputs and outputs retain the same independent mesh/placement digest `c11de0f3b723ccc1146eb1f9440a3ec7befb5f1900961b2c340a16df51246716`. The legacy first, second and diagnostic reopens retain all three exact pattern/pin/parameter triplets; the top seed remains 1729. Ordinary unmarked process fields **do still refresh** (sparse infill 100% to 15%, narrow internal solid substitution 0 to 1). This is not complete recovery of historical print intent; the warning is important, and the owner must inspect other settings before using a salvaged project. The independently named custom control retains 100% and narrow 0 plus all three scripted roles, while native stock remains ordinary monotonic/monotonicline with empty script bindings.

The new reusable `scripts/planepath/pattern-tests/compare_legacy_refresh.py` imports the exact previously committed arc-aware role helper `compare_role_seed.py` (blob `e2014708619f66ec34b0cbed938a8543f68ba67e`). Its actual run PASS proves positive extrusion geometry and role-specific literal motions, not only persisted settings. The legacy reopens have these identical role command and positive geometry fingerprints:

| Role | Commands | Positive motions/arcs | Literal SHA-256 (both reopens) |
|---|---:|---:|---|
| Bottom surface | 4662 | 4050 / 0 | `e84573cbd7cd5077a563bd77013f39b209df683a8605181d89b74e0d7acd6edc` |
| Internal solid infill | 17139 | 13143 / 360 | `531b4d9c54df4b9a244f7ed532d40ed01f9b6a6596feb79e9cbc59822efc5e0c` |
| Top surface | 2976 | 2142 / 2080 | `e25eeeebebb802b6cc7c1512a60d78df77d5a1bc827a7fab17ec641f7ea9f6cb` |

24,777 role-motion commands and 19,335 positive XY/arc motions; exact geometry across valid legacy repeat/reopen. Whole output is not byte-identical. Legacy bottom/top role geometry matches the independent legitimate custom; internal differs after the ordinary density/narrow refresh. Custom retains all 41,638 prior role-motion commands and geometry; stock has 283 / 1891 / 544 literal commands and its actual geometry and literal hashes match the earlier faulty reset's native paths exactly, confirming the new legacy result is not that fallback.

| Output | Bytes | SHA256 |
|---|---:|---|
| legacy first 3MF | 249442 | `ea01dca0af9a261b4551987de082d105690aceb50868cc5b6df76c531bfedd3c` |
| legacy first G-code | 908784 | `3b68e2238c800e5407d57cd6d70d2526c3bf1a37ddc6193ef7b8acf64ccc5cb0` |
| legacy second 3MF | 249385 | `8173fae6a096a82896971d4475dbfeb10066eab8f4c4b29708a65ff2e7673c0d` |
| legacy second G-code | 908520 | `fadf164cdda8ac51022d9577c76d50e3886ce5cd39864f733159d1ecad3f0021` |
| legitimate custom 3MF | 372603 | `ea9549462688d331bf6ab17d667b8f3f0ec0630646acfd4df3a3d0b1d0d6f855` |
| legitimate custom G-code | 1350687 | `b8f4ef4eacd769f5d906b7faf3dd8b4e249301d46405147713d391027639e945` |
| stock 3MF | 81785 | `b11461f62b4fd5f2a1f605bc9e8336c7a2da882d10bddfd550f85a445fd6ca8e` |
| stock G-code | 272396 | `83a1e5c499b417cf05aa63a3ed9d1079b8a0abc590dce2fa3578e13c478c4e76` |

Reproduction of independent compare after these isolated cases: `python scripts/planepath/pattern-tests/compare_legacy_refresh.py <QA-output-root> <historical-reset-gcode> <historical-custom-gcode>`. The root contains copied input names legacy/custom/stock/bad-pin, the named case output directories, the CLI exit receipt and successful legacy diagnostic log as described by the earlier receipts. No owner data or private artifacts included in source publication.

## Disposition

Current exact native legacy refresh guard is independently qualified on the retained real historical counterexample, and newest portable retained for reuse; no need to redownload this candidate. Ordinary interactive GUI Prepare/STEP import/Strength/Browse/actual Preview/export/reopen remains outstanding because no exclusive foreground reservation was provided. No actual printer, physical qualification, source/runtime change, main merge, upstream reconciliation or release. Do not trigger heavyweight CI just to publish this source-only QA record; integrate with the next substantive source checkpoint if desired.
