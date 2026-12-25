# 2026-12-24: `h2/`, the old blade engine, is deleted: the rehearsal (B761, blade-5-delete)

- **Queue item:** ROADMAP B761 (ADR-424; ADR-426 rulings 15 and 17; ADR-436; ADR-437 and its Amendment 1). A rehearsal on
  a local branch, so the human can judge the list from real runs. Not pushed.
- **Why:** the human, 2026-12-24: "all five are merged, start retiring the blade engine".
- **Evidence consulted:** `docs/port/h2-removal-map.md`; a table of what each old check caught, made by four readers and
  corrected by a critic (the critic's word is used below); the traces of `blade-1` to `blade-4`.

**What goes: 77 files, 41,817 lines**
- `h2/` (the engine, its lifted cores, its harness), `tools/h2_*`, `tools/measure_h2_*`.
- `tools/patchspace/` except `metrics.mjs` and `metrics_check.mjs`.
- `tools/labharness/composed_engine_check.mjs`, `tools/labharness/divergence_ledger_check.mjs`, `docs/port/divergences.json`.
- 13 CMake targets, three nightly jobs, and every rule, plant and baseline entry that existed for those files alone.

**Gates, before and after**

| | before | after |
|---|---|---|
| `./verify fast`: gate runs | 86 | 80 |
| `./verify full`: gate runs it adds | 138 | 111 |
| check files that declare themselves wired (`test_table_check`) | 173 | 151 |
| nightly jobs | 6 | 3 |
| CMake targets the flag check reads | 95 | 82 |

Before, `./verify fast` was green at e021c857 (exit 0, 258 s). `./verify full` was not run, before or after. After, every
fast gate was run on its own, and so was every full-only gate but the ones listed as not run.

**Red after, and left red**
- `sandbox_check`: it wants more than 25 scripts that evaluate lab text; 24 are left (34 before). The number is the human's.
- `build_flags_check`, in fast and with `--built`: 13 targets, two direct compiles and the loops' reach are pinned and gone.
  Each needs the human's `--approve`. In memory, with those 15 approvals, it reads no difference.
- `engine2_fuzz_check`: 11 of 1,503 cases, all of them the known blade fault in the engine at 6cd98b5 (ADR-437 Amendment 1).
  The deletion does not touch it: ADR-437 Amendment 1 records the same red on this engine. All 13 plants fired.

**What is lost.** Most replacements run only in the clean room, on another repository.
- **Heard by the human, now guarded here by `engine2_heard_check`** (green, 52 plants fired): the click when a voice is
  stolen (B459), clipping on a chord at the default level (B486), and the grain when member spreads step (B485).
- **Heard, and guarded only in part, in the clean room:** a repeated note that loses its tail (B310), clicks across chords,
  legato and repeated notes (B325; the nearest clean-room check is red today and leaves with the old bank), and the voice
  cap and cull (B313).
- **Heard, with no successor because the cause leaves with the blades:** the click when voices cross and every blade window
  jumps at once (B461). ADR-436 R2 asks that the human is told.
- **Fuzz:** growth has no verdict of its own, a sound some 24 dB too loud passes, and there is no nightly deep run.
- **Soak:** nothing here soaks the new engine (B765).
- **RealtimeSanitizer:** at least 659 scenarios become one schedule of the test plug-in's shell. The clean room's text lint
  misses several allocation rules and exempts whole files that hold audio-thread code; ours reads stubs until the engine
  lands here.
- **A frozen render of a whole patch:** none exists for the new engine, so a small change inside every tolerance is unseen.
- **Flush-to-zero:** the switch is still tested; that every replay ran inside it is judged only by the fuzz's host rows.
- **The click detector:** its engine half went. No gate runs it on any engine, and no row holds two of its stages.
- **Tools with no successor:** the level-matched A/B page for two engine builds (ADR-220 item 2 asks for one), the threshold
  fit to the human's ratings, the aliasing attribution, and CPU cost by stage (B684 and B757 are open).

**Decisions made here**
- `golden_pin_check` now requires the four source pins by name; the deleted lift check was the one that refused a lost pin.
- `engine_enrolment_check` is red for any file back under `h2/`.
- `engine2_cleanroom_check`: the control that asked a recipe for `/h2/engine/` could no longer fire, so it plants a file.
  The deny-list is unchanged.
- `h2` roots left the scopes of eight checks together with their plants. Lowered baselines (ADR-426 r15): weakening, only
  entries of deleted files and four skip lines in `verify`; tolerances, eight entries and three excluded values; goldens, 43
  to 36; parity floors, only the old engine's.
- The three nightly jobs are removed, not re-pointed: the fuzz needs the engine's repository, which no GitHub runner has,
  prints no case count for the runner, and this Mac has no nightly runner yet (B756).

**Alternatives rejected**
- Lowering the sandbox floor, or approving the flag pin: the human's.
- Deleting `onset_ref_check`: it only says that the legacy core still gives its own old numbers, but it was not on the list.

**Open questions**
- The archive tag holds 67 of the 77 files as they were deleted. `tools/patchspace/metrics_engine_check.mjs` is not in it (it
  was split from `metrics_check.mjs` later) and nine others differ. A second tag on the last commit with `h2/` closes that.
- `docs/design/listening-pass.html` imports two deleted files, so it will not start. The 36 ratings of B340 are in a browser:
  export them before the page goes. The page is the GUI session's.
- `docs/H2-PLAN.md`, the charter and the parameter lock's note still speak of the old engine in the present tense.

**Verify, on this branch after the deletion**
- Release build of the whole tree: done, `auhost` included.
- Fast gates, one at a time: 78 of 80 exit 0; red are `sandbox_check` and `build_flags_check`. Two of the 78 are skips on
  this Mac, as before (`sluice_hold`, `mailbox_delivery`).
- Full-only gates run: all green but the two named above. `rack_check` green in 1,044 s on the engine at 6cd98b5, with
  clones of the filter and delay modules at their pins; `state_contract_check` read the 1,413 saves it left.
- Not run: `gui_webview_check`, `rtsan_check`, `admission_check`, `tsan_stress_check` (none reads a deleted file); the
  sanitizer job past its name list (that parses: 68 oracles, 35 and 33 a shard); the GitHub jobs; other platforms.
- `.harness/last-verify.json` in this worktree is the green fast run from before the deletion (e021c857), not of this tree.
  `./verify` cannot be green here until the human's two answers and the engine fix are in.

**Numbers**
- Whole branch against e021c857: 43,836 lines out, 412 in before this file (`git diff --shortstat e021c857`).
- Code alone (`git diff --numstat`, files ending .cpp .h .mjs .py .js .sh .cmake .yml, with `verify` and `CMakeLists.txt`):
  29,780 out, 319 in. JSON is 12,118 of the rest and is never counted as a reduction (ADR-436 ruling 1).
- The deletion commit: 77 files, 41,817 lines.
