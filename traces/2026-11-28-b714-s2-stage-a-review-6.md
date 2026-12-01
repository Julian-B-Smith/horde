# b714-s2-stage-a-review-6 — the restore-order outcome is gated in the tree (vst3_save_bench, both orders, an unpatched control that must crash); APPLY's guard rule reads by position

- **Queue item:** B714 S2 stage A (ADR-418; B719 folded in by the human's ruling). Fix round 6 of the stage A review, under the lead's direction of 2026-11-29 and the rulings ADR-418 r6 and r7.
- **Why:** Two major findings.
  - Finding 1. The round 5 README bullet and trace said "the tree has no host-free VST3 drive". That was false: `tools/vst3_save_bench.cpp` is one. It loads the built bundle as a host does and calls `setState` without ever calling `setComponentHandler`. Because of that false claim, the outcome the patch exists for (a host that restores before it sets a handler does not crash) was held only by text rules.
  - Finding 2. Control C12 of `clap_wrapper_patch_check` fired only on the `!componentHandler` spelling. `if (componentHandler == nullptr) return;` read green, and no control reached the guard-position branch.
- **What changed:**
  - `e622f9bb` changes `tools/clap_wrapper_patch_check.py`. `rule_guarded` now reads `param_rescan` by position. Above the first `setNormalized(` it allows:
    - no `return` except upstream's `if (vstflags == 0) return;`, exempted by its exact text (no flag asked means nothing to refresh);
    - no line naming `componentHandler` except a guard line and its guarded call.

    The negation rule and the guard-position rule stay. C12 is now four controls. Each keeps the guarded call at the end and must produce its own rule's message:
    - C12a: `!componentHandler` return.
    - C12b: `== nullptr` return on two lines. It must not fire on the negation message, so it is the position rule's own must-fail.
    - C12c: the guarded call moved above the refresh. It must produce only the guard-position message. This is the branch no control reached before.
    - C12d: the no-flags return widened with `|| componentHandler == nullptr`. This shows the exemption is exact.

    The reviewer's exact mutation now gives two errors (returns before, tests the handler before). Before, it gave `[]`.
  - `4117957f`:
    - `tools/vst3_save_bench.cpp` gains `--inactive`, which skips `setupProcessing` and `setActive` and only deactivates what it activated. It also gains `-` as the chunk argument (load nothing, so `<bundle> - <out>` dumps a fresh save). The header says a gate now reads its output, while the tool itself asserts nothing.
    - `tools/engine-preview/CMakeLists.txt` builds it as the preview tree's own `vst3_save_bench` target, under `if(APPLE AND TARGET base-sdk-vst3)`. It is not in build.sh's target list.
    - `tools/vst3_restore_order_check.py` is new, with a `WIRED: ./verify full` header. `./verify full` runs it right after `clap_wrapper_patch_check --built-preview`. The chunk is the patched bundle's own fresh save, with its `preset N` line changed to another preset. Two orders: active (`setActive` before `setState`) and inactive (`setState` right after `initialize`).
      - PATCHED: exit 0, `setState(N bytes) -> kResultOk`, and `getState` returns the chunk byte for byte (not the fresh save).
      - CONTROL: the same preview, configured from the patched tree's own cache (every `HORDE_*` and `FETCHCONTENT_SOURCE_DIR_*` entry, its bank) into `build-rack/preview-vst3-unpatched-control`. The build tree's copy of `wrapasvst3.cpp` is replaced with the bare submodule's file before the VST3 target builds. The BUILT rule must first read that tree as UNPATCHED. The same bench run must then die on SIGSEGV or SIGBUS, after the last step before `setState` printed and with no `setState` result printed.
      - SKIPPED (with a `KIT-GATE skipped:` receipt) only when part C had no engine.
    - `tools/engine-preview/README.md` drops the false sentence and names the in-tree check. It says the earlier paragraph was wrong.
    - `verify` gets the gate line.
  - `5077962d`: the control's configure passes no `CMAKE_BUILD_TYPE`, as in rack_check's part D (the preview CMakeLists defaults to Release). With one, `build_flags_check` read it as a new entry point whose pin needs a human approval. The first `./verify fast` went red on that.
- **Which control route, and why:** the full-only build of the preview VST3 against the unpatched wrapper.
  - `apply_patch.cmake` refuses an empty `-DPATCH` (it is a FATAL_ERROR), so "an empty PREVIEW_CLAP_WRAPPER_PATCHES list" cannot be configured as such.
  - A CMake switch that skips the patch would give the product build a seam that builds the wrapper unpatched.
  - So the check swaps the one file in its own control tree. This fails closed: if a configure re-runs during the control's build, it re-applies the patch, the control then does not crash, and the check reads red.
  - Measured cost: the first control build took 106 objects at `-j4`, niced, about 15 s. The whole check took 19 s wall time.
  - lldb on the control (`--inactive`): `EXC_BAD_ACCESS (code=1, address=0x0)` at `ClapAsVst3::param_rescan(unsigned int) + 504`. That is the crash path the patch closes.
- **Evidence consulted:**
  - `tools/vst3_save_bench.cpp` (whole).
  - `CMakeLists.txt:600-615`.
  - `libs/clap-wrapper/src/wrapasvst3.cpp:1198-1246` (param_rescan, including the upstream `if (vstflags == 0) return;`) and `:271-274`.
  - `libs/patches/apply_patch.cmake:28-45` (the empty-list refusal).
  - `tools/engine-preview/CMakeLists.txt:22-23, 53-70`.
  - `tools/engine-preview/preview_plugin.cpp:2840-2862` (state_load always rescans on success).
  - `tools/rack_check.py` parts C and D.
  - `tools/build_flags_check.py:31, 280-326` (entry points).
  - `tools/test_table_check.py:33-48`.
  - The round 5 trace `traces/2026-11-28-b714-s2-stage-a-review-5.md`, whose sentence "The tree has no host-free VST3 drive, so the harness stays in scratch" this entry corrects. Traces are append-only, so that file is unedited.
- **Alternatives rejected:**
  - Wiring `build-release/vst3_save_bench` from the root build. A worktree has no build-release and could not run or prove the check. The preview tree has the same SDK target.
  - Requiring the crash frame to name `param_rescan`. That needs lldb in the gate. The signal plus "died inside setState" is held instead, and the frame is recorded above.
  - Adding the check as a part E of rack_check. The brief and the lead name rack_check's parts A-D, and a separate gate keeps its receipt line.
- **Verify:**
  - `nice -n 10 ./verify fast`: exit 0 at `5077962d` (`.harness/last-verify.json`: target fast, exit 0, git 5077962d). `test_table_check` reports 153 check files declaring WIRED. The first run, at `4117957f`, exited 1 on `build_flags_check` (entry_points `tools/vst3_restore_order_check.py`). `5077962d` fixed that.
  - `HORDE_WEIR_DIR=… HORDE_SCAPE_DIR=… HORDE_PREVIEW_ENGINE=6cd98b5 nice -n 10 python3 tools/rack_check.py`: `rack_check: GREEN`, exit 0, at `5077962d`. A was clean GREEN with 17 plants fired, and B, C and D were GREEN (D: 0 violations).
  - Then, in `full`'s order: `clap_wrapper_patch_check.py --built-preview` OK, exit 0, and `vst3_restore_order_check.py` GREEN, exit 0. Both controls died on SIGSEGV, and both patched orders returned the chunk.
  - `./verify full` was not run whole. It is human-paced and macOS-local per the charter.
- **Open questions:**
  - The chunk is still a difference chunk (32 bytes, `preset 3`) until r5's self-contained save lands. The check's `preset N` substitution is written to survive that change, and it goes red with a named reason if the line disappears.
  - Each `full` run's two control crashes may leave macOS crash reports under `~/Library/Logs/DiagnosticReports`. Not checked.
  - Still open from round 5: the AU's early restore, Live's own call order, the upstream proposal, and the unguarded `tail_changed`.
