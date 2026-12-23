# 2026-12-23 — Halving, batch 1: code with no user (B760)

- **Queue item:** ROADMAP B760, the safe list of ADR-436 ruling 3 (the human, 2026-12-23, by poll: "Yes, all of it").
  This branch was cut from `origin/main` at `0cb583ad`, before the ADR-436 records merged. Delegated by the lead to a
  scoped implementer, from the lead's survey of the same commit.
- **Why:** 35 tracked files, 6,756 lines, that no gate, workflow or live tool reads. 16 build targets go with them
  (15 executables and one plug-in library, plus SWARM-FX's CLAP, VST3 and AU wrappers), so every full build is shorter.

**What was deleted**

| group | files | lines |
|---|---|---|
| 15 unwired legacy probes: `registry_dump`, `corner_probe`, `enable_probe`, `shell_bench`, `save_bench`, `glidepath_probe`, `tailprobe`, `paramfunc_smoke`, `paramleak_probe`, `ratchet_probe`, `robustness_matrix`, `pitch_probe`, `morphscope_probe`, `bendsweep_probe`, `gain_probe` | 15 | 2,836 |
| SWARM-FX: `src/swarmfx_clap.cpp`, `swarmfx_entry.cpp`, `swarmfx_entry.h` (ADR-179 planned it) | 3 | 476 |
| Tools with no user (ADR-427 L4): `scratch_b18_two_osc_matrix.cpp`, `port_gap.py`, `quadrant_cost_bench.cpp`, auhost's `voices-1.json` and `voices-16.json` | 5 | 1,609 |
| `tools/wavetable_s0/` | 6 | 1,096 |
| `tools/blade-archive/` | 6 | 739 |

**What changed with them**
- `CMakeLists.txt`: the 15 executables, the SWARM-FX block, and the comments that described them. The comment that said
  `mixer_check` is not in `./verify` was false (`verify:1485` runs it) and would have been left above an unrelated
  target, so it now sits on its own target and is true.
- `tools/build_flags_pin.json`: 16 targets and `dynamic_loops` re-pinned with the tool's own `--approve`, citing
  ADR-436 ruling 3. `tools/build_flags_check.py` no longer names `SWARMFX-impl` as a plug-in target.
- `docs/armor/weakening-baseline.json`: lowered by `weakening_check.py --tighten` (two entries; it can't raise one).
- `docs/armor/tolerances.json`: the 19 entries of deleted files removed. The tool has no command for a removal, so a
  script used its own load and save functions, after proving that they rewrite the untouched file byte for byte. The
  diff is 171 deleted lines and no added one, so no surviving tolerance moved.
- `tests/feature_tests.tsv`: MIX-5 (`oracle` was already `none`) now says NOT TESTED instead of pointing at
  `enable_probe`; BND-21 keeps its oracle, `mpe_check`, and loses the 48 kHz repeat that only `glidepath_probe` made.
- `docs/ROBUSTNESS.md` and `docs/MEASUREMENTS.md`: what can no longer be measured. `docs/PARKED.md` entry 21,
  `README.md`, `docs/archive/BLADE-ENGINE.md` (use the tag), `docs/wavetable/S0-RESULTS.md` (use `0cb583ad`),
  `docs/standards/LINT-SPEC.md`, `docs/standards/TEST-STANDARD.md`.
- Comments that named a deleted tool, in `denormal_check`, `state_check`, `measure_cpu`, `vst3_save_bench`,
  `param_id_lock_check` and `registry_decl`. The only change outside a comment or docstring is one printed line in
  `denormal_check`.

**Coverage lost, stated**
- **Denormal timing.** `robustness_matrix` was the only denormal timing with a control and a stall threshold. It was run
  by hand, on an M3, where its own control could not fire. It was not the only denormal timing: `cpu-derate.yml` still
  runs `user_patch_bench` on x86 with and without flush-to-zero, and judges neither.
- **Allocations in `process()` at 192 kHz.** The gates check 44.1, 48 and 96 kHz.
- **ADR-100's enable OFF** (tails killed, new notes only) has no oracle. It had none in any gate before either.
- The save, tail, ratchet, gain and shell cost benches were hand-run diagnostics. None is replaced.

**Evidence**
- **No live reader.** Each basename and stem was grepped over the tracked tree, and the dependency graph of `0cb583ad`
  was read for edges into the 35 files: every one comes from a CMake target removed here. No other file lost its last
  user.
- **The tag holds the blade archive.** All six files have the same git blob on `0cb583ad` and on `blade-engine-final`,
  which is on the remote at `39bc2e23`. The archive page records that the bank renders were reproduced from clean
  checkouts of the tags on 2026-11-24; that was not repeated here.
- **The gates are the same list.** `verify`, `.github/` and `.claude/` are unchanged. `test_table_check` counts 166 wired
  and 4 unwired checks before and after.
- **28 static checks, each run before and after, all exit 0 both times:** include, license_audit, h2_rules,
  engine_enrolment, param_id_lock, test_identity, golden_pin, golden_registry, tolerance_registry, roadmap, design_chain,
  test_table, banned_api, weakening, ledger_owner, armor_coverage, release_path, playbook, h2_rt_lint, private_name,
  binary_hygiene, nan_latch, module_neutral, engine2_cleanroom, build_flags, choc_patch, clap_wrapper_patch and
  `armor_dashboard --check`. The two patch checks ran their reduced set: this worktree has no submodules. Counts that
  moved: build_flags 110 to 94 targets, tolerances 166 to 147, weakening markers 79 to 78, include 205 to 185 files.

**Verify:** not run here. No configure or build was done either; the lead runs `./verify` before the PR is called ready.

**Left open**
- `CLAUDE.md` line 133 still says that the E1 effects ship in `src/swarmfx_clap.cpp`. It is now false, and was left for
  the lead: this session may not change that file on another agent's word.
- `src/hypersaw_debug.h`, `src/time_core.h` and `src/gui/gui.html` name deleted tools in comments. `src/` is frozen
  (ADR-186 item 1), so they stay.
- The archive tag for the files that only main's history holds (ADR-436 R1) is the lead's.
- MIX-4 still says that `mixer_check` is not in `./verify`. It is; the row predates this branch and was not touched.
