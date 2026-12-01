# b714-s2-stage-a-review-3 — MorphOn's reactivation render hears the edits; the restore-wins saves compare whole; pluginval on the wrapped VST3 recorded as Layer-E

- **Queue item:** B714 S2 stage A (ADR-418 r1, H1; B719 folded in by the human's ruling), fix round 3 of the stage A review.
- **Why:** The reviewers found three gaps. (1) In MorphOn the render leg of `reactivation_keeps_edits_run` could not tell a reset from a kept patch. Its "edits heard" control also passed without hearing the edits. (2) Three S2 restore-wins checks still compared only the fx lines of the save. (3) Nothing measured the wrapper path that the human's Ableton ask runs through.
- **What changed:**
  - Commit `0065b92c`: `tools/engine-preview/smoke.cpp`.
    - MorphOn now makes a second corner edit, `mix.osc1` in corner C, to 0.9375, or to 0.0625 if the engine already holds 0.9375. With the morph on, the waypoint sets `osc1.detune` at every pad position and the count holds `out.level`. That is why the first corner edit and the engine edits went unheard. Corner C does weigh at the pad (0.3125, 0.6875), and `mix.osc1` has no waypoint, mode or lock there. The first save must hold the new corner line.
    - The `plain` control now gets the same S2 fixture and, in MorphOn, the same morph system (one shared lambda, `morph_system`). The only thing it lacks is the engine and corner edits, so "edits heard" now means the edits.
    - `ReworkLegs` reports the save leg and the render leg separately. On `preview-plant-reactivation-resets` the call site requires each leg to read 0 in all five modes, not only the conjunction. That adds 10 checks: the smoke went from 536 to 546 ok lines.
    - These comparisons are now whole saves (`again == chunk`):
      - `restore_while_waiting`, formerly at :1923
      - the replay race, formerly at :2534
      - the page-load race, formerly at :2908
    - The three H4-bound fx-only comparisons (`stopped`-change, late-set and second-change runs) now have a comment. It says why they are partial: the save is made while a change is due, so it writes the shadow's old engine values under the new index (H4). It also names the stage that makes them whole: the one fixing H4 under r2.
  - Commit `910e79ca`: `tools/engine-preview/README.md`. It describes the MorphOn heard edit, the matched control and the per-leg plant checks. It also records the pluginval run (below) as Layer-E.
- **Evidence consulted:**
  - `smoke.cpp`: `reactivation_keeps_edits_run`, its call site, `restore_while_waiting`, the replay race, the page-load race, and the fx-only sites. `preview_plugin.cpp`: `plugin_activate` (the plant at :2228), `build_morph`, `state_load`.
  - The reviewers' log lines from `build-rack/preview.log`. In round 2, on the plant in MorphOn, the render read 1 and edits_heard read 1.
  - The round 2 trace. `tools/tolerance_registry_check.py`: a first draft used `own_mix < 0.5`, which the registry read as a new tolerance. It was replaced by an equality, the idiom the detune value already uses, and the registry now reads 0 changed.
- **Measured (smoke, this tree):**
  - On the shipping build, the MorphOn reactivation (44.1 kHz/512 and 48 kHz/128) reads: save byte-identical 1, 0 lines apart; render 1; edits heard 1; texts kept 1.
  - On the reactivation-resets plant in MorphOn: save 0 (6 lines apart; it was 5 before the `mix.osc1` line), render 0. In round 2 the render read 1.
  - The render leg compares the reactivated instance with a restore of the first save. Its inputs differ from round 2 only by the `mix.osc1` corner edit, so the edit is what lets the render see the reset. This is entailed from the code, not tested by a separate run with the edit removed.
  - In Live and Restored the plant's render leg reads 0, as before. In every mode edits_heard reads 0 on the plant: the reset leaves the subject equal to the matched control.
  - The restore-wins runs pass with whole-save comparisons, and their plants still fail (smoke GREEN, 0 failed).
- **Layer-E, measured, never gating (finding 3):**
  - pluginval 1.0.4 (`/Applications/pluginval.app`), `--strictness-level 10 --validate-in-process --skip-gui-tests`, on `build-rack/preview/build-6cd98b5/assets/horde-engine-preview.vst3`. This round leaves the plug-in's source untouched, so this VST3 is the one this branch ships.
  - Result: exit 1, **FAILED**. All 230 failures are in "Plugin state restoration" ("<param> not restored on setStateInformation"). Every other test completed. pluginval's own vst3 validator was skipped (no validator path set).
  - The VST3 installed on 5 November in `~/Library/Audio/Plug-Ins/VST3/`, from before ADR-418, fails the same test the same way (239 failures). So this predates stage A.
  - Logs: `pluginval-vst3.txt` and `pluginval-vst3-installed-nov5.txt` in this session's scratchpad (untracked, not committed).
  - The AU was not run. pluginval reaches an AU only when it is installed, and the brief does not ask for an install.
  - The human's Live check (AU and VST3, a save and reopen, a sample-rate change) stays human-run and not yet run.
- **Alternatives rejected:**
  - Moving the waypoint off `osc1.detune` instead of adding a heard edit. That would change what the MorphOn system holds, and the reviewer's fix names the added edit.
  - Asserting only the MorphOn render leg. All five modes are asserted, since Live and Restored already read 0 and the stricter check costs nothing.
  - Changing `state_load` to rescan synchronously, to try to fix the pluginval failure. It is outside this round's findings, it changes the plug-in's behaviour toward the host, and the failure's mechanism is not established.
- **Verify:**
  - `nice -n 10 ./verify fast`: exit 0, "verify: 6 gates recorded, 1 skipped: sluice_hold" (no local/sluice link). `.harness/last-verify.json` has git `5c2d2679` with this round's edits uncommitted, tree `6eeaa44b`. That tree equals commit `910e79ca`'s tree.
  - `HORDE_WEIR_DIR=… HORDE_SCAPE_DIR=… HORDE_PREVIEW_ENGINE=6cd98b5 nice -n 10 python3 tools/rack_check.py`, on the same tree: exit 0, `rack_check: GREEN`.
    - A: clean GREEN, 17 plants FIRED.
    - B: 0 violations.
    - C: smoke `GREEN (0 failed)` with 546 ok lines, bridge_test GREEN, gui GREEN.
    - D: 0 violations, the schedule ran whole, 2 reactivations.
- **Open questions:**
  1. The wrapped VST3 fails pluginval's state restoration on this branch and on the 5 November build. The mechanism is a hypothesis, not established: `state_load` asks for a rescan only later, through `request_callback` and `on_main_thread`, so a host that reads the wrapper's values before its next main-thread callback reads the values it last set. Whether Live is exposed to this, and whether ADR-418 r2 or r3 or a later stage should own it, is the lead's call. A ROADMAP row may be warranted.
  2. The human's Layer-E Live check is still not run. pluginval reads parameters only, so it replaces nothing in that check.
  3. The H4-bound fx-only comparisons stay partial until the H4 stage.
