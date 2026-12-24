# 2026-12-24: the flush-to-zero switch leaves `h2/` with its own check (B761, step 1)

- **Queue item:** ROADMAP B761 and ADR-436 reading R4: retire the blade engine `h2/`. Delegated by the lead to a scoped
  implementer, on a branch cut from `origin/main` at `96be35ad`.
- **Why:** `flush_to_zero.h` is live code (the test plug-in, the FX rack and the h2 gates run under it) in a folder that
  will be deleted, and only h2 gates judged it. It needed its own check and a home that stays, before anything is deleted.

**What changed**
- **Records (the lead):** ADR-437, the human's four rulings on the retirement; B458; new rows B764 (voice resets) and B765 (the soak).
  B761's own row is updated by the fuzz's PR: an edit here conflicts with the bench-carry PR, which edits the rows on either side.
- **`tools/flush_to_zero_check.cpp`, new, in `./verify full`.** It includes the header and no engine. It enters the
  switch from eight hosts (four rounding modes, flush-to-zero off and on) and carries over what the FZ, ROUND and WORD
  controls of `tools/h2_engine_stream.h` judge about the switch. Its no-switch control runs every time.
- **`h2/flush_to_zero.h` is now `shared/flush_to_zero.h`.** Same namespace, same code: only comments and the `#error`
  text changed. `tools/engine-preview` used `h2/` for this header alone, so its include path now names `shared/` only.
- **Seven scanners read `shared/`**, each with a planted control of its own except `test_identity_check`:
  `h2_rt_lint_check`, `banned_api_check`, `include_check`, `playbook_check`, `weakening_check`, `h2_rules_check` and
  `test_identity_check`. The brief named the first five; the last two would also have stopped reading the header.
  `h2_rules_check` gained one rule: `shared/` includes neither `src/` nor `h2/`.
- **`engine_enrolment_check`** now watches `shared/` too: any code file there is red unless named with its reason, as in
  `h2/`. Two new controls plant an engine in `shared/`.
- **After an independent review** (approve with notes; no blocker): the enrolment guard above; a WALL row in the new check
  (arithmetic in the caller's own lambda must run inside the switch); a host with x86-64's exception masks cleared; the
  header's path in two live proposal documents; `shared/` denied to the clean-room recipe; ADR-437 quotes the poll's
  options and says what it amends.
- **`tools/build_flags_pin.json`:** one new target, recorded with `--append`.
- **`isolatedJumps`** moved from `tools/h2_frame_hold_check.mjs` to `tools/click_detector_check.mjs`. The frame-hold and
  spread-ramp checks import it from there, so the click detector no longer needs a file that will go.
- `docs/armor/catalogue.json` (R1, R3 and the symptom-clamping row) and its dashboard, `README.md`, `h2/README.md`.

**Alternatives rejected**
- **`tools/rack/` as the header's home.** The h2 tools and any engine-only tool would include from the rack, the playbook
  scan skips every path under `tools/`, and the real-time lint would need a one-file exception there.
- **`--approve` for the flag pin.** That command records a human approval. The tool's `--append` exists for a new target
  whose flags equal its class's, and alters no entry.

**Evidence**
- **The check fires.** 17 faults planted in copies of the header, each red on the row expected of it, and both unplanted
  copies green (arm64, and x86-64 under Rosetta 2): no write at all, flush never set, forced-off left on, rounding left
  alone or set toward zero, word not restored, restored in part, restored on return but not on a throw, a bit too many
  set or cleared, two modes swapped in the report, a read-back that always says flushed or always nearest; on x86-64 also
  FTZ without DAZ, DAZ without FTZ, and a sticky flag set.
- It is green at -O0, -O2 and -O3 with Apple clang, at -O3 with Homebrew clang 23, and under address and undefined
  sanitizers with Homebrew clang. Apple clang's address sanitizer aborted at start-up here, before any check code.
- **The WALL row fires.** With the no-inline attribute removed from a copy of the header, WALL alone is red at -O2, on arm64
  and under Rosetta; a header that leaves rounding alone is still red on ROUND, WORD and TAIL. The seventeen plants above ran
  before this row existed.
- **The scanners fire on the real file.** One banned token appended to `shared/flush_to_zero.h` in the tree turned each of
  the seven red, naming the file; each was green again after the restore.
- **The h2 engine is unchanged.** 659 of 659 digests equal between `96be35ad` and this branch, in the parity and the
  product build, and equal to the committed references. The gate itself printed SKIP: this Mac has Node 26 and the
  references are keyed to Node 24, so the comparison was made by hand on the printed rows.
  `h2_engine_parity_check`: GREEN, 656 of 659 at parity, 3 excluded as chaotic; FZ, ROUND and WORD all PASS.
- **The detector is unchanged.** `click_detector_check` (synthetic and engine halves) and `h2_frame_hold_check` print the
  same bytes from the old scripts and the new ones on one engine binary.
- **No pinned oracle changed shard.** By `sanitize_oracles.sh`'s own rule, shard 1/2 goes from 39 to 40 names (the new
  check, last), shard 2/2 stays at 38, and every name keeps its place. Names pinned in `sanitize_unbuilt.pin` stay put.
- Static checks, exit 0 before and after: the eight edited ones plus test_table, build_flags, golden_registry,
  tolerance_registry, private_name, ledger_owner, h2_lift, golden_pin, armor_coverage, `armor_dashboard --check` and
  `sandbox_check`.
- **The header's other users build.** `rack_test` (clean build): GREEN. The test plug-in's library, smoke, bridge test,
  demo render, whole-span build and no-flush plant all compile; `bridge_test`: GREEN. The first configure stopped because
  Weir's folder is off the pin, so both builds used read-only clones at the pins in `tools/rack/pins/`.
- `h2_spread_ramp_check`, whose import changed: GREEN, its DETECTOR row PASS.

**Verify:** `./verify full` exit 0 on 9654804e (the lead, this Mac, Weir and Scape at their pins; skipped: `sluice_hold`).
The commit after it changes only this trace and one ROADMAP row, and is judged by `./verify fast`.

**Not run, or not proven**
- `h2_engine_fma_control`, the RealtimeSanitizer probe (syntax-checked only), the rack's plants and the test plug-in's
  smoke. All of them see the header's new path and nothing else.
- Linux and Windows. CI builds the check on both and runs it on Linux. On Windows the switch is compiled and never run,
  as before. The header has no branch for arm64 under Microsoft's compiler, so such a build stops at the `#error`; CI's
  Windows build is x64.
- Rosetta ignores a cleared exception mask (measured: all six read back set), so a switch that set or cleared one would
  show only on a real x86-64 CPU. A planted "sets the masks" fault read green here, as expected. Linux CI is the first
  place that is judged, and no plant has been run there.

**Left open**
- `docs/proposals/` and a sent notice in `integrations/loupe/` name the old path and stay as history.
- What the FZ, ROUND and WORD controls judge about the h2 engine's own replays (each ran inside the switch, and a host's
  mode cannot move its bits) leaves with those gates. Nothing yet proves the same of the engine that replaces it.
- **Open question, not from this branch:** the main checkout's `.harness/last-verify.json` holds a red `fast` run of
  2026-12-17 at `a756e756`, seven days before this work. The stop hook read it when this session ended. What made that run red was not looked into.
