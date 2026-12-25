# What the deletion of `h2/` must do to the gates that stay (B761)

**DONE 2026-12-24**, on branch `blade-5-delete` (`traces/2026-12-24-blade-5-delete.md`): every row of both tables below,
except what only the human may rule. Left red for the human: the sandbox evaluator floor and the `--approve` calls on
`tools/build_flags_pin.json` (with the class names in `build_flags_check.py`, which are part of that pin). Left as it
was: the `h2` stub in the parameter lock. The four `h2` notes in `docs/port` stay, because files that stay cite them.
What this map missed: `engine2_cleanroom_check`'s control that adds `/h2/engine/` to a recipe went red (it plants a file
now), and the not-built pin needed no edit, since the oracles that left did not move any name to the other shard.
The rest of this page is the map as it was read before the deletion.

Read on branch `blade-4-prep`, 2026-12-24. Line numbers drift; search for the text. "Simulated" means the retiring paths
were removed from a scratch copy, without editing `./verify` or `CMakeLists.txt`, and the single check was run there.

Retiring: `h2/`, `tools/h2_*`, `tools/measure_h2_*`, `docs/port/divergences.json` and the `h2` notes in `docs/port`,
`tools/patchspace/` except `metrics.mjs` and `metrics_check.mjs`, and `composed_engine_check.mjs` and
`divergence_ledger_check.mjs` in `tools/labharness/`.

## Edits the deletion PR makes

| File | Gist | What to do |
|---|---|---|
| `verify` fast | `h2_rules_check`, `h2_lift_check`, `h2_rt_lint_check`, `h2_ab --self-test` | remove the lines (`rt_lint_check` stays) |
| `verify` fast | `metrics_engine_check`, the divergence ledger | remove the blocks |
| `verify` full | `composed_engine_check`, dependency tree, fidelity scan, listening pass | remove the blocks |
| `verify` full | the `h2` swarm, scalpel, engine, self-digest, harness, lift and RealtimeSanitizer legs | remove the blocks |
| `verify` full | `click_detector_check --bin h2_harness_render` | drop the engine leg or give it another renderer; `--synthetic` stays |
| `verify` comments | `parity_floor` and `flush_to_zero` blocks name `h2` gates | edit |
| `CMakeLists.txt` | the `h2_*` and `measure_h2_*` targets | remove |
| `tools/engine_enrolment_check.py` | the `h2/` rules, their plants and `HARNESS` constants | nothing required; may be cut to the no-`h2/` half |
| `docs/armor/engines.json` | four units under `h2/` | remove them (counted, not judged, until then) |
| `docs/armor/catalogue.json` | rows R1, R3, R5, R6, R10, R11, S5 name gates that go | re-point; S5 keeps only `engine_enrolment_check`; add `rt_lint_check` to R1; regenerate the dashboard |
| `docs/armor/goldens.json` | entries and `evidence` lines that cite `h2/`, `tools/h2_*`, `tools/patchspace/` | remove or re-cite (simulated: red) |
| `tools/golden_registry_check.py` | rule `PINS` reads `h2/README.md`; rule `DATA` globs; four exclusions | re-point `PINS` to `docs/armor/content-pins.md`; drop the stale exclusions (simulated: red) |
| `docs/armor/tolerances.json` | eight tolerances and three excluded values in the `h2` parity and stream files | remove (simulated: red) |
| `docs/armor/content-pins.md`, `tools/golden_pin_check.py` | `PIN_SOURCES` lists `h2/README.md` | drop that entry (simulated: red until then) |
| `tools/build_flags_pin.json` | `h2` targets; two direct compiles; `dynamic_loops` | `--approve` per removal, the human's (simulated: red) |
| `tools/build_flags_check.py` | classes `h2_parity`, `h2_product`, `h2_fma_control` | rename or drop; `auhost` is the only `h2_product`-class target left |
| `tools/ledger_owner_check.py`, `.github/CODEOWNERS` | `h2/engine/selfdigest.*`; the lift ledger's note | remove both together (simulated: selftest red) |
| `tools/labharness/sandbox_check.mjs` | the `patch-space check` and `h2 parity renderer` plant families; the green line says 8 | remove the two rows and say 6 (their scripts are gone) |
| `tools/labharness/sandbox_check.mjs` | evaluator floor `> 25`; 24 remain | the human's ruling on the threshold (simulated: red) |
| `tools/labharness/sandboxed_node.mjs` | profiles for the retiring `.mjs` files | remove (nothing forces it) |
| `tools/parity_floor_check.py` | floors for `h2_swarm_parity_check`, `h2_swarm48_check`, the two stream gates | remove; the new baseline is pre-approved (ADR-426 r15) |
| `tools/sanitize_oracles.sh`, `tools/sanitize_unbuilt.pin` | `HEAVY` names six `h2` oracles | remove them; re-check which shard each name lands in |
| `tools/nightly/jobs.json`, `.github/workflows/nightly.yml` | three jobs build `h2_harness_render` | remove or re-point (ADR-426 r15 says re-point) |
| `.loupe/config.json` | role rules under `h2/` | remove |
| `tools/serve_labs.py` | serves `calibrate.mjs` and `dependency_tree.json` to two labs | remove, and tell the GUI session about the labs |
| `tools/param_id_lock.json`, `param_id_lock_check.py` | an `h2` stub block | nothing required |
| `docs/standards/LINT-SPEC.md`, `STYLE-GUIDE.md` | name `h2_rt_lint_check`, once by line number | point at `tools/rt_lint_check.py`, which now holds the stripper |
| `tools/onset_ref_check.cpp` | comments name `composed_engine_check` | edit the comment |
| `tools/auhost/analyse.mjs`, `tools/test_table_check.py` | import or mention `tools/patchspace/` | nothing: `metrics.mjs` stays |

## Green over nothing once `h2/` is gone

None of these turns red by itself, so each needs a decision in the deletion PR.

- `weakening_check`: `h2/` stays in `SCOPE` and `DSP_PATHS`, and baseline entries for deleted files stay.
- `banned_api_check`, `include_check`, `test_identity_check`: their `h2` roots match nothing. The `banned_api_check`
  selftest builds its own `h2/`, so its `DIRS` and selftest change together.
- `playbook_check`: `ENGINE_GLOBS` still lists `h2/**`, and its green line still says so.
- `engine_enrolment_check`: green with **no engine tested**. Its line says so.
- `sandbox_check`: profiles for deleted files are not reported.
- `sanitize_oracles.sh`: a `HEAVY` name with no oracle is skipped.
- `nightly_check`: judges the runner, not whether a job's scripts exist. `tools/nightly/jobs.json` can keep naming
  `tools/h2_fuzz_check.mjs`, `tools/h2_soak_check.mjs` and `h2_harness_render`; a missed edit first shows in the nightly run.
- `serve_labs_check`: `tools/serve_labs.py` can keep listing the deleted `calibrate.mjs` and `dependency_tree.json`.
- `golden_pin_check`, once `h2/README.md` leaves `PIN_SOURCES`: it checks the rows that are there, so the four source pins
  of `docs/armor/content-pins.md` (`swarm_core.h`, `force_core.h`, `glide_core.h`, `parity_check.cpp`) can be dropped with
  no red. The holder that leaves is stricter: `h2_lift_check` fails when its ledger loses a `src_blob`. The deletion PR decides whether the check requires those four paths
  by name (the file also has no code owner).

## Where a green line proves little

`engine2/core` here is stubs. `rt_lint_check`, `engine_enrolment_check`, `banned_api_check`, `include_check`,
`playbook_check` and `weakening_check` read those files and judge next to no engine code. Only `shared/` is live code
under them. The real engine brings its own suite; until it is in this tree, horde's `./verify` has no fuzz, soak,
RealtimeSanitizer run or enrolment over it. `tools/rack_check.py` part D is a separate, pinned-commit check.

## Not covered here

Prose in `README.md`, `CODEMAP.md`, `docs/wavetable/`, `docs/design/` and the charter was not surveyed.
