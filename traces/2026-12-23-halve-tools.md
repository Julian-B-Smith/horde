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
  `enable_probe`, and states ADR-100 Amendment 1 (enable ON re-strikes held notes) in place of the rule it replaced.
  MIX-4 names `mixer_check` as its oracle: the case is there and `./verify full` runs it, so its "NOT in ./verify" was
  false. BND-21 keeps its oracle, `mpe_check`, and loses the 48 kHz repeat that only `glidepath_probe` made.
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
- **Tail decay.** `robustness_matrix` failed a cell whose tail was above -60 dBFS after 3 s, on the heavy patch, at 44.1,
  48, 96 and 192 kHz. No gate judges that patch's tail at any rate, or the plug-in's tail above 44.1 kHz. `tailprobe`
  failed a run over 1.4 s to -60 dB at the default release. `notefuzz_check` is what is left: 44.1 kHz, no FX, the
  release at its 5 ms minimum.
- **ADR-100, all three things `enable_probe` asserted.** Enable OFF kills the tails; enable ON re-strikes held notes with
  no fresh note (Amendment 1); the switch alone is enough, with no volume move (A3). None has an automatic oracle, and
  none had one in a gate before. MIX-5 records the first two; MIX-7, a human row, holds the third.
- **`corner_probe`, 8 cases.** Still gated: an unarmed edit sticks (`offcorner_check` section 6), an armed edit lands in
  its corner and reads back (`intent_check` TE1, `state_check`'s morph-field case), exempt holds (TE4), and the
  reported owner matches the value at the four exact corners (S5x, resolver on). Found in no gate: that the 13 scale ids
  exempt as a unit, that the eight scanned globals can be exempted, and what the owner map says for an exempt parameter
  or with the morph off.
- **`paramfunc_smoke`.** It failed if any of ids 71 to 86 left the plug-in's output unchanged. `parity_check` still pins
  what each of those 16 does in the core, and `paramscope_check` that each id reads back what was set. No gate asserts
  that a change made through the plug-in's own id is heard, for the 16 as a set.
- **`glidepath_probe`** failed on ADR-111's drag and anchored bend at 44.1 and 48 kHz. `mpe_check` gates both cases at
  44.1 kHz (BND-21).
- `registry_dump` aborted when its keys misaligned. The other probes passed or failed nothing they measured: save,
  ratchet, gain, pitch, bend sweep, morph scope, parameter leak and shell cost. All were run by hand; none is replaced.
- No gate ran any of these probes, so no gate lost a check. Porting `enable_probe`'s assertions into `mixer_check` would
  close the first gap worth closing; it is new coverage and was not done here.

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
- **After the review fixes** (a second commit: this trace, MIX-4, MIX-5, `docs/ROBUSTNESS.md` and one comment in
  `stability_check`), 14 of those checks and `armor_dashboard --check` were run before and after, all exit 0.

**Verify (the lead):** `./verify fast` exit 0 on 2bded81c. The first `./verify full`, with a fresh configure and build, exited 1
at `admission_check`, row A10, for Scape only. Scape's folder was on its unfinished branch `q040-level` (985bfa4), whose
`reverb.h` calls `std::cos` and `std::sin` without including `<cmath>`; Scape's file fails the same way compiled alone,
outside this repo. With `HORDE_SCAPE_DIR` at the pin in `tools/rack/pins/scape.pin` (8350fb8), `admission_check` exits 0.
A full run stops at its first failure, so each red hid the steps after it. The second full run, on 9b28708f with Scape
pinned, exited 1 at `rack_check`: Weir's folder was on `lab/comb-batch4` (48ce8b4), not at the pin in
`tools/rack/pins/weir.pin` (92ff8af). The third, on the same commit with `HORDE_SCAPE_DIR` and `HORDE_WEIR_DIR` at clones of
the two pins, ran to its end and exited 0. It skipped two gates: `sluice_hold`, and `conformance_check`, whose private
headers this worktree lacked. With those headers copied in, `conformance_check` was built and run alone: exit 0.

**Left open**
- `src/hypersaw_debug.h`, `src/time_core.h` and `src/gui/gui.html` name deleted tools in comments. `src/` is frozen
  (ADR-186 item 1), so they stay.
- The archive tag for the files that only main's history holds (ADR-436 R1) is the lead's.

**Added by the lead:** `CLAUDE.md` no longer says SWARM-FX ships. ROADMAP B4 is closed (nothing left to build), and
B454 item 2 is closed by the deletion of `registry_dump`.

**Open question:** on this Mac, `./verify full` is red whatever horde branch is under test, for two reasons outside this
repo: `admission_check` until Scape's branch includes `<cmath>` or its folder is back on the pin, and `rack_check` until
Weir's folder is back on its pin. The include is Scape's to fix; both folders are their owners' to move. Until then a
full run needs `HORDE_SCAPE_DIR` and `HORDE_WEIR_DIR` set to clones at the pins.
