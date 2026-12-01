# b714-s2-stage-a-review-2 — a reactivation keeps the sound's texts; every reactivation run reads what no save carries

- **Queue item:** B714 stage 2, ADR-418 stage A, review fix round 2 (B719 "work survives sessions" folded in by the human's ruling, as the lead's brief relays it). The human asked: "when ableton saves, whatever was being worked on is what loads, not just whatever was last saved to a preset within Horde". Base: `c6ee3d4c`, the stage A trace (`traces/2026-11-28-b714-s2-stage-a.md`).
- **Why:** the reviewers found three major gaps.
  1. H1 was incomplete. With the morph off, a reactivation gave the sound the preset's ratios texts.
  2. The reactivation oracle could not see it. Its render reference was a restore of the same save, and that save does not carry the texts, so the reference lost them the same way. The oracle also never reactivated with the morph on.
  3. Nothing held the host's real path (AU or VST3 through clap-wrapper) or another sample rate and buffer size.
- **What changed:**
  - Commit `3c9d2bc7`: `preview_plugin.cpp`, `CMakeLists.txt` and `build.sh`.
    - In `build_morph`, a kept build with the morph off gives the engine the audible corner's texts through `set_ratios`. Before this, it wrote the engine's bank-state texts over that corner. Only a text the engine refuses falls back to the preset's.
    - `inactive_load` gives that corner the preset's own texts, as a build's load does. The activation's kept build now plays the corner's texts, so without this an inactive load and an active load could play different texts.
    - For a restore's build nothing changes on any chunk a save writes: `load_morph` gives the audible corner the preset's own texts, and a save never writes that corner.
    - New plant `preview-plant-reactivation-resets-texts`, which puts the overwrite back. It is registered in CMake and build.sh.
  - Commit `2461c714`: `smoke.cpp`.
    - `texts_in` reads the page frame's corner texts (`ratios`) and heard texts (`texts`) after a hello. This is state that no save carries.
    - `reactivation_keeps_edits_run` asserts in every mode that the texts are the same before and after the reactivation.
    - New mode MorphOn: Live's edits, then the morph on with law 0.25 and glide 0.0625, the pad at (0.3125, 0.6875), a waypoint, a lock, a key mode with a count, and TIN with clamp off. The work check requires every one of those lines in the first save.
    - `reactivate` takes a rate and a buffer size. Live and MorphOn also run at 48000 Hz with 128 frames.
    - New `reactivation_keeps_texts_run`, on Clockwork, the one entry whose own osc1 text is not the common one and whose blades play it.
      - Setup: a restored chunk whose corner D holds the common text, then the morph turned off on D.
      - Assertions: the frame's texts are kept; the heard text before is corner D's (control); the save is the same; and the render differs from a restore of the save, which loses the text (r5's limit).
      - Both reactivation plants must fail it.
  - Commit `6d25001a`: `README.md`.
    - H1 now states what a reactivation keeps, the sound's texts included, and how each is held.
    - "Not covered" names the texts no save carries as a limit until r5.
    - The reviewer's Live check is recorded as Layer-E: human-run, not yet run.
  - No existing check, plant, threshold or input was removed or relaxed. The existing runs keep every assertion they had, and the texts comparison is added on top.
- **Evidence consulted:**
  - `preview_plugin.cpp`: `build_morph`, `build_slot`, `load_preset_morph`, `inactive_load`, `apply_morph_edit`, `morph_to_events` (the hand-over), `save_sound`, `morph_state`, `load_morph`, `state_load`, the frame's `ratios` and `texts` members, `publish_heard_texts`, and the skip path.
  - `morph_core.cpp`: `decode` (`morph.audible` is a 4-option Step, so v 1 is corner D).
  - The generated bank (`bank_embedded.inc`): 162 entries hold `"1, 5/4, 3/2"` for both oscillators; Clockwork's osc1 holds `"1, 7/6, 7/4, 21/8"`.
  - `bridge_core.cpp`: no page message sets a text.
  - The stage A trace.
- **Measured (smoke, this tree):**
  - In the existing modes (Live, Restored, MorphOn) every text is the preset's own throughout, so their new texts comparison reads "kept 1" on the reactivation-resets plant too. The comparison guards those modes; it cannot catch a reset there, which is the reviewer's point and why the texts run exists.
  - The texts run on the shipping build:
    - Before: corner D `"1, 5/4, 3/2"`, heard `"1, 5/4, 3/2"`, with Clockwork's own text in corners A to C.
    - After: the same. The render is apart from the restore (1).
  - On `-reactivation-resets-texts` and on `-reactivation-resets`:
    - After: corner D and heard are `"1, 7/6, 7/4, 21/8"`, Clockwork's own.
    - The render equals the restore's (texts_heard 0).
    - So the render check discriminates on its own, independently of the frame read.
  - An earlier attempt on Trance jitter heard no difference, because its texts are not played. That is why the run uses Clockwork.
  - MorphOn on the reactivation-resets plant: the saves are 5 lines apart, so it fails as required.
  - The 48 kHz/128 runs behave as the 44.1 kHz/512 runs do, on the shipping build and on both plants.
- **Alternatives rejected:**
  - Keeping the pre-deactivation heard texts in a new Plugin member. That adds state, and a restore or inactive load between the deactivation and the activation would have to invalidate it. The audible corner's texts already hold the sound's texts through the hand-over, so no new state is needed.
  - Narrowing the README instead of fixing. The brief's item (1) says "a reactivation keeps every edit".
  - A render twin that is never deactivated. Its engine clock moves on and gives a difference for the wrong reason (smoke.cpp `fresh`'s own note).
  - A reference that restores a chunk with the audible corner's text. It shares the kept-build path under test: the detector-shares-assumption trap.
- **Verify:**
  - `nice -n 10 ./verify fast`: exit 0, "verify: 6 gates recorded, 1 skipped: sluice_hold" (no local/sluice link). This ran on the working tree whose content was committed as `3c9d2bc7`..`6d25001a`, and again after this trace's commit (see the report for that hash).
  - `HORDE_WEIR_DIR=… HORDE_SCAPE_DIR=… HORDE_PREVIEW_ENGINE=6cd98b5 nice -n 10 python3 tools/rack_check.py` on `6d25001a`: exit 0, `rack_check: GREEN`.
    - A: clean GREEN, 17 plants FIRED.
    - B: 0 violations.
    - C: smoke `GREEN (0 failed)`, 536 ok lines, and bridge_test GREEN.
    - D: 0 violations, the schedule ran whole, 2 reactivations.
- **Open questions:**
  1. The Layer-E Live check (AU and VST3, a save and reopen, a sample-rate change) is recorded, not run. The CLAP smoke cannot see clap-wrapper's call order or threads. Whether Live has a CLAP host is the review's statement, not checked here.
  2. From reading the code, not measured: the skip path (`plugin_process`, silent engine) publishes heard sets but not heard texts. A hand-over while silent shows stale `texts` in the page until a block renders. `texts_in` reads after a message, a block that renders, so this run is unaffected. This is pre-existing, and the fix was not made: it is outside the brief's findings.
  3. r5 (a later stage) must carry the sound's texts in the save. Until then a host restore with the morph off gives the sound its preset's texts, which is now a README limit.
