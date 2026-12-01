# wavetable-refocus-421-r8 — fix round 3 on round 5 (the human's rulings R1-R7)

- **Queue item:** unqueued here: the lead's ADR-421 refocus drafting (the lead writes DECISIONS and ROADMAP).
- **Why:** Four critic findings on 48ba20a8. (1) R1 moved timed runs to the checkpoints, so S4's timed run (decision 6,
  CONTRACT I6) now falls at checkpoint 2's night, after S4 closes; marked not ruled whether decision 6 holds S5a or is
  adopted on S4's instruction count; C2 and §5.4 now state S2's timed run is checkpoint 1's night, after S3 is built on
  scheme (ii). (2) Round 62 brings the global LFOs and routes that WT-P2's cells, the baked states and E2E-3 also
  need, not only MS-29 and BB-F10; a sentence after reading (b) marks host automation and route-less loads versus
  waiting for step 11b as not ruled, and the S8 row, E2E-3 and E2E-5 point at it. (3) TEST-PLAN no longer cites WT-P3
  (which still says each stage's own night) for the checkpoint rule; amending WT-P3 is the lead's (out of scope,
  protected spec). (4) Step 10: S7 at its own pinned commit (§8.1), not "today's clean-room commit".
- **Evidence consulted:** CONTRACT.md §5.4 (:549-596), §5.6 S8 row, §6.1, §7 C2, I6; INTEGRATION.md §8.1, §11 steps 5
  and 10, decision 6; TEST-PLAN.md :86-88, E2E-3, E2E-5, E2E-8; specs/SPEC-WAVETABLE.md WT-P2 (:317), WT-P3 (:318);
  clean-room engine `engine2/core/morph/resolver.cpp:530` ("routes are round 62's") and no "lfo" under `engine2/core`.
- **Alternatives rejected:** deciding decision 6's timing (needs a ruling); choosing host automation for checkpoint 4
  (invents a method); editing WT-P3 (out of the three-file scope and a protected spec).
- **Verify:** `./verify fast` exit 0 on the working tree over 48ba20a8 (total 189 s; 6 gates recorded, 3 skipped:
  sluice_hold, license_audit, choc_patch), committed unchanged as 59fc8c94.
- **Open questions:** (1) decision 6 / I6: hold S5a until checkpoint 2's night, or adopt on S4's count (human).
  (2) Reading (b)'s extension: S7, S8 and checkpoint 4 by host automation with route-less baked states, or wait for
  step 11b (lead, then human). (3) WT-P3 amendment in the same PR (lead). (4) Carried: does R2's "today's engine"
  include rounds 63 and 64; R5 "ingest" vs G3 "import"; step 11b's night and `s8-3`; WT-46 `random` slot empty;
  does step 12 wait for 11b.
