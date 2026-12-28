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
| `./verify fast`: gates called | 87 | 81 |
| `./verify full`: tool calls it adds (renders and controls included) | 150 | 112 |
| the same, each name once | 138 | 111 |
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
  The deletion does not touch it. All 13 plants fired. **On the clean room's fix, dde27f8, it is green** (1,499 cases, 0
  failures, 13 plants), and so is `engine2_heard_check` (56 rows, 52 plants). Both ran through `HORDE_PREVIEW_ENGINE`; the pin
  has not moved, and that is the lead's. dde27f8 changes one file of the engine, `blade/dc.cpp`.

**What is lost.** Most replacements run only in the clean room, on another repository.
- **Heard by the human, now guarded here by `engine2_heard_check`** (green, 52 plants fired): the click when a voice is
  stolen (B459), clipping on a chord at the default level (B486), and the grain when member spreads step (B485).
- **Heard, and seen here without a plant of its own:** a repeated note that loses its tail (B310). A critic planted that
  fault in the engine (with an instant cull) and twelve steal rows of `engine2_heard_check` went red; the cull alone left it
  green, so the rows saw the repeat. No standing plant holds it, here or in the clean room.
- **Heard, and not guarded here at all:** the fade when the voice cap culls a note (B313, B323): with an instant cull
  planted, both engine checks here stay as they were, and the clean room's plant for it never touches the engine. Clicks
  across chords, legato and repeated notes (B325): the nearest clean-room check is red today and leaves with the old bank.
  ADR-436 R2 asks for a replacement that fires on a plant; the cull, B325 and B461 have none.
- **Heard, with no successor because the cause leaves with the blades:** the click when voices cross and every blade window
  jumps at once (B461). ADR-436 R2 asks that the human is told.
- **Fuzz:** growth has no verdict of its own, a sound some 24 dB too loud passes, and there is no nightly deep run.
- **Soak:** nothing here soaks the new engine. Armor row R5 is a hole, owned by B765, expiring 2027-01-31 (ADR-437 ruling 3).
- **RealtimeSanitizer:** at least 659 scenarios become one schedule of the test plug-in's shell. The clean room's text lint
  misses several allocation rules and exempts whole files that hold audio-thread code; ours reads stubs until the engine
  lands here.
- **A frozen render of a whole patch:** none exists for the new engine, so a small change inside every tolerance is unseen.
- **Flush-to-zero:** the switch is still tested; that every replay ran inside it is judged only by the fuzz's host rows.
- **The click detector:** its engine half went. No gate runs it on any engine, and no row holds two of its stages.
- **Tools with no successor:** the level-matched A/B page for two engine builds (ADR-220 item 2 asks for one), the threshold
  fit to the human's ratings, the aliasing attribution, and CPU cost by stage (B684 and B757 are open).

**Decisions made here**
- `golden_pin_check` now requires all nine pins by name; the deleted rules, lift and parity checks were the ones that refused
  a lost pin. A row dropped from a clone's list is red for each of the nine.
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
- The archive tag holds 67 of the 77 files as they were deleted, all of the engine's source among them.
  `tools/patchspace/metrics_engine_check.mjs` is not in it (it was split from `metrics_check.mjs` later) and nine others
  differ. A second tag on the last commit with `h2/` closes that.
- `docs/design/listening-pass.html` stops at start from the moment this merges: it loads two deleted files, and
  `docs/design/index.html` still links to it. Both are the GUI session's. No rating is at risk: both passes were exported, 36
  of 36 each (B344).
- `docs/H2-PLAN.md`, the charter and the parameter lock's note still speak of the old engine in the present tense.

**Verify, on this branch after the deletion**
- Release build of the whole tree: done, `auhost` included.
- Fast gates, one at a time: 79 of 81 exit 0, run again on 2026-12-25 on the final code; red are
  `sandbox_check` and `build_flags_check`. Two of the 79 are skips here, as before (`sluice_hold`, `mailbox_delivery`).
- Full-only gates run: all green but the two named above. `rack_check` green in 1,044 s on the engine at 6cd98b5, with
  clones of the filter and delay modules at their pins; `state_contract_check` read the 1,413 saves it left.
- Not run: `gui_webview_check`, `rtsan_check`, `admission_check`, `tsan_stress_check` (none reads a deleted file); the
  sanitizer job past its name list (that parses: 68 oracles, 35 and 33 a shard); the GitHub jobs; other platforms.
- `.harness/last-verify.json` in this worktree is the green fast run from before the deletion (e021c857), not of this tree.
  `./verify` cannot be green here until the human's two answers and the engine fix are in.

**Numbers**
- Whole branch against e021c857: 43,842 lines out, 455 in, this file left out (`git diff --shortstat e021c857`).
- Code alone (`git diff --numstat`, files ending .cpp .h .mjs .py .js .sh .cmake .yml, with `verify` and `CMakeLists.txt`):
  29,785 out, 330 in. JSON is 12,119 of the rest and is never counted as a reduction (ADR-436 ruling 1).
- The deletion commit: 77 files, 41,817 lines.

**After two critics (2026-12-25)**
- Fixed: five reference pins could be dropped unseen (`golden_pin_check`); two folders had left `golden_registry_check`'s scan
  for no reason, and an exclusion covered 17 files where three are pinned; R5 did not say that the gap is open; the README named the
  tag as the last commit with `h2/`; the four engine notes, the shell's acceptance list and the archive page read as if the
  engine were still here; comments in `metrics.mjs` pointed at deleted tools.
- Left: `click_detector.mjs` names a deleted tool in comments, but its two copies are held byte for byte.
- `engine2_heard_check` now says in its header that it does not see the cull.

**After step 3 was merged in (2026-12-25)**
- Step 3 at 8972d6f2 (`./verify full` exit 0 there) brings the pin to dde27f8 (ADR-438) and its own text for the same armor
  rows. Its rows were kept: the gates that leave and each "Until h2/ is deleted" block went, `rt_lint_check` joined R1, and
  the counts in R10 and R11 are this tree's (36 goldens, 82 targets). S1 is this branch's. So R5 reads `hole` here, which
  answers the question the first critic raised.
- `engine2_fuzz_check` is no longer expected red. What stays red until the human answers: `sandbox_check` and
  `build_flags_check`.

**The human's answers (2026-12-25, ADR-437 Amendment 2)**
- Delete the 77 files; lower both counts; accept three heard faults without a check for now, with B767 to build two of them;
  let the A/B page go and rebuild it later.
- `sandbox_check`: the floor on evaluators went from more than 25 to more than 20 (24 are left); its floor on node entries did
  not move. `build_flags_check --approve` ran 15 times, for exactly the 13 targets, two direct compiles and the loops' reach
  it had named. Both are green.
- No second archive tag: main's history is never rewritten, so the ten files that the tag lacks or holds in an older version
  can be read there, and `docs/archive/BLADE-ENGINE.md` says so.
- The charter's sentence on the old composed engine now says that it is gone.

**`./verify full` after the deletion (2026-12-25)**
- At 0fc6237a, with steps 2 and 3 and the human's answers in: exit 0 in 1,659 s, tree unchanged. One gate skipped,
  `sluice_hold` (no local folder to scan). The fuzz, the heard-faults check, `rack_check`, both restore-order checks and
  `state_contract_check --runtime` all ran on the engine at dde27f8. So did the four gates listed above as not run after the
  deletion: `gui_webview_check`, `rtsan_check`, `admission_check` and `tsan_stress_check`.
- The GUI session read its pages for loads from the deleted folders: `listening-pass.html` is the only one that breaks. It
  takes that page, its data, the link and the ledger row in its own PR.

**The listening page joins this PR (2026-12-26)**
- The GUI session's commit ca48ef66 (GUI-98 A2) is cherry-picked here: the page, its data file, the link and the ledger row.
  It cannot land alone, because on main `./verify full` still runs the page's check. The human's "Delete it" was read in that
  session's own transcript, not taken from its message.
- `golden_registry_check` loses the exclusion that this branch had given `listening-pass.json`. In all: 79 files, 44,302 lines.
- Two records ride along: ADR-385 A2 (a private backup for `horde-wavetable`) and Loupe's exchange 007 (its brief, horde's
  reply, its closing notice).
