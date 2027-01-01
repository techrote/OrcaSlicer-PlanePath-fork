# PlanePath integration — exact-source profile gate and import metadata guard (2027-01-01 03:17 UTC)

Parent PR #29: `1918822bdd93e875b4e6121388e37a6bd08176f0`. This is a source checkpoint; native qualification of the candidate remains pending. Do not merge merely because the receipts below pass.

## Evidence: mutable validator is a real qualification defect

| Workflow | Exact build source | Result |
|---|---|---|
| Dec 9 Check profiles 48218405707, job 148012021692 | `44571b2dc8dfccf5a44da48d6e71949e79613ca5` | 1248/1248 successful slices |
| Jan 1 Check profiles 53075168735, job 164351679676 | `15cb3c12ab75ed50baf57ab34d30d8e3fdf8b4c6` | 71/1249 failed, with default process selection errors; Python profile audit, system, subtype and all 11 custom fixture releases passed |

Both jobs downloaded the same moving URL ending in `nightly-builds/OrcaSlicer_profile_validator_Linux_Ubuntu2404_nightly`; neither logged the exact binary digest or source revision. GitHub compare of these synthetic merge commits returns four changed paths only—`src/libslic3r/Fill/Fill.cpp`, `tests/fff_print/test_fill.cpp`, and the earlier two documentation files. No profiles, default process tables, CI profile workflow or validator source changed in the comparison. January's extra slice count and known unchanged profile/source confirm the test was not reproducible; this does **not** prove every recorded failure was caused by nightly drift or establish that the fork's own validator is green.

The old Dec 9 exact Windows artifact is retained by QA and must not be re-downloaded. The January full CI 53075168880 was still in progress at inspection (four focused workflows green; Linux dependency/build and Windows dependency jobs active as described by jobs). Do not dismiss its real result or cancel it to make this patch look green.

## Exact-source CI correction

* Existing PlanePath CI Linux build now supplies the artifact named with the same run's full `github.sha` plus platform. Producer and consumer check their actual `git rev-parse HEAD`; producer records exact Git commit, binary length and SHA-256 in a small strict JSON receipt. Consumer downloads only by same-run artifact name and validates those bytes before execution. This reuses the existing Linux build; no second native build just for validation. The original build_all aarch64 consumer remains compatible with the additional receipt file.
* Move the direct named `Check profiles` job into PlanePath CI after the Linux build; keep all five existing checks, continue-on-error status aggregation, explicit failure gate, PR artifact, and identical actual validation arguments including the external custom fixture check. A failed/skipped Linux prerequisite now explicitly fails the check rather than silently skipping it. Keep read-only permissions at the validation job. No mass profile edits, ignored errors, or changes to native flow.
* Preserve profile validation trigger coverage on main and release/* including scripts, resources and PrintConfig.cpp. Preserve old named standalone workflow as a manual alias to the same reusable pipeline in profile-only mode (no Windows/audit/unit jobs); the ordinary PR pipeline runs both platforms and all original tests. The local shell/Powershell commands still offer an upstream nightly for advisory comparison but warn it is not the source-matched CI validator.
* Existing full CI Linux artifact already provides a native source-matched validator precedent; the January x64-only pipeline previously did not request it. We broaden the producer to publish both Linux arch cases rather than depending on an unrelated variable/arm build.

Qualification so far: 10/10 Python receipt unit tests pass (exact, wrong source, same-length mutation, truncation, wrong identity, malformed metadata, missing, empty, abbreviated and nonzero CLI refusal). All three workflow YAMLs parse; structural witness checked direct job name, preserved exact old five commands except executable path, retained strict failure expression, source build prerequisite, receipt verification, same-run artifact identity and manual alias. All Check profiles shell blocks and local bash wrapper pass bash syntax parsing. Actual hosted workflow validation (including new exact native profile sweep) remains pending. PowerShell textual documentation changes not executed locally.

## Standalone profile intent

The independent print QA lane reproduced loss of all three scripted bindings and process density when a standalone modified profile masquerades as stock (`from=system`, stock name, empty inherits/diff). Legitimate custom `from=user` retained 41,731 role-specific native G-code motions after export/reopen; machine G-code strings still changed and full print output is not byte-identical. See exact fixture and hashes in nearby QA WIP.

Source audit of `src/OrcaSlicer.cpp`: the externally loaded process branch marks `from=system` as system and `different_settings_to_system` is empty by default; reload applies the canonical system values for omitted difference keys. This is ordinary intentional stock refresh, not a proven general GUI bug. The candidate explicitly rejects a standalone system-tagged process carrying a scripted sentinel, a nonempty package pin, or authored parameters across any of the three roles, before any slice/export. Native stock defaults are unchanged; `from=user` and `from=User` use the existing authored process path, as do distinct names/parent handling. The CLI diagnostic tells the person to save a user process; it does not silently reinterpret preset ownership or alter system files. Current installed stock presets remain native; a future explicitly designed stock script catalogue would need an ownership contract rather than removal of this guard. Embedded project settings, machine/filament profile handling, GUI or runtime are untouched.

Same exact new production guard helper passes 37/37 standard C++17 host assertions (compile `g++ -std=c++17 -Wall -Wextra -Werror -Isrc scripts/planepath/evaluator/stock-process-guard-host.cpp -o /tmp/guard-host && /tmp/guard-host`). Native Catch regression uses actual DynamicPrintConfig defaults and each role, tests active selection, dormant pin, dormant params and authorized user origins; it will compile/run in the normal exact native CI. No claim of native candidate execution yet. This is intentionally a narrow PlanePath safeguard, not a general change to upstream system preset refresh semantics.

## Admission handoff

1. Include this source checkpoint with the earlier QA and Pattern Lab receipts/oracle (exact raw blobs preserved). Run ordinary source-matched Linux/Windows CI and the new exact-source Check profiles. If actual source-built validator fails, investigate the actual default process selection causes rather than downgrading/waiving the check.
2. On exact new Windows package, use the prior QA's A/B washer configurations again in a fresh isolated output: stock-tagged A must return nonzero with `Scripted PlanePath` and the explicit from=user diagnostic, and must produce no sliced project or G-code; user B must slice and reopen successfully with all three independent pins, explicit parameter seed, density and role-specific G0/G1/G2/G3 motions retained. Preserve ordinary fresh native stock process as positive control. Do not use a physical printer.
3. Ordinary GUI Prepare/Strength/Browse/Preview/export/reopen with legitimate custom process plus actual STEP import remains outstanding. Compare exact outputs using Pattern Lab's arc-aware coverage oracle, not G1-only metrics or physical print claims. Finish exact fork baseline qualification before starting official upstream reconciliation.

**No merge, deployment, native publication or physical print attempted this wake.**
