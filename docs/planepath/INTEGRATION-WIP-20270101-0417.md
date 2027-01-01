# Integration WIP — 2027-01-01 04:17 wake

## Exact hosted evidence

Observed PR #29 head `c527fb7e986c23eda4f0ff684702dc73e58f5cab`, draft, mergeable; base main `66e051aa5a5320626fb60156f502822f876771ba`, synthetic merge `0e0a323708d1e6f3c64e91ea40f1174587cd2014`. Five focused workflows are green. Full CI 53085978266: source audit and both Lua dependency refresh/cache jobs succeeded; Linux build succeeded (archive artifact 18379459147); actual Linux native unit tests job 164391021823 succeeded. Check profiles job 164391021738 checked source and bytes of this run's validator, found zero profile audit errors/warnings, and logged `All 1248 slice(s) succeeded`; subtype and custom preset tests passed. Windows native build was still running at inspection. This closes the previously unrepeatable moving-nightly validation defect with actual source-built evidence, not a waiver. Preserve exact current-head Windows result as an admission requirement.

## Independent actual Windows qualification of changed standalone profile guard

On DevRig, used predecessor PR head `6c52145ac6e3038ab68339066220edc5cd72d637`, run 53081650947, exact portable artifact 18381380131, 258718201 bytes, zip SHA-256 `91f7e23c9550892989bb1cb576617075cf2da01cc3e119f93bdec39c3e1d6a7a`. Package manifest source commit `0b405e1eddf4bc18b469349818fd4bce985ab24a`, tree `26e4e624298b2e1c6b59e806c616c3049870c2ea`, Lua 5.5.1-pp2. All 4,574 listed files verified size and SHA-256 with zero unexpected files. Comparison of both synthetic merges and both PR heads shows four added documentation/oracle files only: no runtime/CI source changed after this predecessor. Native production-equivalent witness is valid for the specific guard, but does not establish exact current-head package admission.

The existing private fixture's annular washer and detached machine/filament profile were reused. Each first slice ran with a fresh output and data directory; the custom reopen used its private data directory, no owner profile. CLI arguments as in earlier QA, hidden native executable, no printer or network print operation. Three independent controls:

* Modified stock-tagged process (same prior fixture, `from=system`, stock name, authored script paths): exit -5; explicit `Scripted PlanePath: a process loaded from a standalone file cannot declare from=system with authored script settings. Save it as a user process (from=user, distinct name, optional system parent) before slicing or exporting.` No 3MF or G-code produced.
* Unmodified native stock process (detached `flat1.json`): exit 0; produced 71,593-byte project and 233,791-byte G-code. Reopened project settings contain native monotonic/monotonicline patterns, empty script bindings, 15% sparse infill.
* Unique independently named `from=user` custom fixture: exit 0, exported project; reopening the project with no process/machine overrides also exits 0. Both contain the same exact bottom Hilbert, internal chevron-meander and top seeded-ribbon IDs/version/SHA pins; top parameters amplitude 0.23, layer_shift 0.125, seed 1729 and wavelength 7.5; 100% sparse infill, 0.2mm layer, two bottom and top shell layers. Computed literal G0/G1/G2/G3 command sequence after each `; FEATURE:` and excluding non-role commands after layer-change marker; UTF-8 joined with LF and trailing LF. All three role sequences exactly match after reopening:

| Role | Commands | SHA-256 both |
|---|---:|---|
| Bottom surface | 4662 | `e84573cbd7cd5077a563bd77013f39b209df683a8605181d89b74e0d7acd6edc` |
| Internal solid infill | 34000 | `07f6550a7b37e808bfe801526f0b701315120c29a41edf71be16935df7d3c574` |
| Top surface | 2976 | `e25eeeebebb802b6cc7c1512a60d78df77d5a1bc827a7fab17ec641f7ea9f6cb` |

41,638 role-motion commands matched; whole G-code is not byte-identical. No physical print claim. Retained local outputs for reuse (not a release):

| Output | Bytes | SHA-256 |
|---|---:|---|
| Native stock project | 71593 | `ec00d2281f34d48af5fbdf7221e4caa132d03ab310d2caafe0f0098ae76c085d` |
| Native stock gcode | 233791 | `47f41cbdaceebf2ac460b986d312be4688da732fe3f7caa4db8a667b3860c07e` |
| Custom initial project | 361750 | `2a4270cfc6fa40a9d421266c2108e8c038875570773afc66069f727d3cfe7b81` |
| Custom initial gcode | 1311665 | `3560493a2456cb245d177f8a6ec56ca6dcfe863a24704214edece2f1e30acd27` |
| Custom reopened project | 372602 | `120e14caea06b57efcaebdcd4b732d3f8f43ace471f2dd313805bfdc79229a86` |
| Custom reopened gcode | 1350687 | `b21e43c4eda639179959bdbec9f4dab6522b95b479b5b306ed7dc5765e6a23da` |

## Admission disposition

The guard's prescribed regression is now independently validated on actual production-equivalent native Windows. Latest source-matched native Linux CI and profile audit succeeded. The exact newest Windows package, tests, and ordinary GUI Prepare/Strength/Browse/actual sliced Preview/export/reopen with legitimate custom process and direct STEP import remain outstanding; no foreground reservation was provided and offscreen CLI does not substitute for these. Do not merge yet or start upstream reconciliation. Do not repeatedly re-download this predecessor package; only obtain exact final candidate if required. No source/runtime revisions, upstream submission, physical printing, merge or deployment performed this wake. Journal is source-only evidence; avoid an unnecessary full CI rebuild solely for publication while the current exact run is still compiling if the integration lead elects to defer it.
