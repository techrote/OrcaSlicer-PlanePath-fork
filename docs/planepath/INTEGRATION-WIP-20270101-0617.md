# Integration WIP — 2027-01-01 06:17 UTC

Exact PR #29 head `c527fb7e986c23eda4f0ff684702dc73e58f5cab`, synthetic merge `0e0a323708d1e6f3c64e91ea40f1174587cd2014`, draft. All six prior hosted workflows are green on that exact head. The 04:17 QA source-only journal independently qualified the predecessor's standalone modified stock-tagged process rejection; the current head already contains that guard at src/OrcaSlicer.cpp:2345–2361. This change does not repeat it.

## Adjacent project-import defect and bounded correction

The older QA-produced stock-mislabeled 3MF in PRINT-QA-WIP-20270101-0236.md explicitly contained scripted selections but blank process override metadata. It had been accepted by an older native build and subsequent reopen silently replaced its scripted bindings. The already landed standalone --load-settings guard prevents creating that particular malformed export now, but the existing project path did not protect the active fields of already-authored older projects.

`PresetBundle::project_different_keys` supplies a nonempty set even for blank columns. Both CLI src/OrcaSlicer.cpp load_project_preset and GUI-oriented PresetCollection::load_external_preset invoke `Preset::load_external_config`, which calls update_non_diff_values_to_base_config. That function replaces any unmarked differing option with the base system value. This can discard an explicit active scripted role's pattern, package pin and parameter text independently.

The candidate makes an explicit project-side `scriptedplanepath` selection retain those three keys as a unit during the existing process-preset refresh. Only TYPE_PRINT is affected; native role fields and unrelated settings retain upstream semantics. The project itself and supplied original diff metadata are unchanged; the effective refresh set is local. A warning identifies incomplete metadata and asks the operator to inspect other refreshed process settings. This cannot infer all missing override metadata for a mislabelled historic project; review ordinary settings before preparing an actual print. It is not permission to manufacture, nor evidence of physical performance. Existing invalid or missing pins still encounter normal validation; we do not silently replace them with native fills.

## Qualification

Four exact source preimages were validated against current Git blob identities. The original standalone C++17 host compiled and passed 37 assertions. Candidate `stock-process-guard-host.cpp` compiled with -Wall -Wextra -Werror and passed 133 assertions: the original 37 plus all 8 combinations of incomplete diff columns for each of 3 roles, idempotence, native-role stale pin negative controls, and absent-pattern negative controls (96 additional assertions). This is actual compiled production helper coverage, not the complete slicer.

A production native Catch2 regression in test_scripted_plane_path.cpp calls Preset::load_external_config with real default process configuration and actual registry pin, 24 generated role/mask cases, verifies all 3 role triplets, unchanged input, and ordinary wall_loops refresh. This new test requires the next full slicer build and has NOT been executed locally; do not claim candidate native GUI/CLI qualification. Before admission, run exact native CI and use the resulting package to reopen the legacy malformed project (private copy) and independently named custom project, including ordinary GUI/STEP and actual G-code preview/export. Verify explicit script role preservation plus normal options, and do not assume all historic settings can be recovered.

## Source-only reconciliation

Two older manifests' three paths (annular helper, 02:56 pattern journal, 02:36 QA journal) are already present with exact proposed Git blob identities. Nine other previously deferred new evidence/oracle paths were verified absent at this head and are integrated with this fix; their own journals state source and execution scope. No new evidence is invented or old test rerun solely to publish documentation.

No upstream merge, physical print, public release or foreground UI was performed.
