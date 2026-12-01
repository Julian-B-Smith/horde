# wavetable-refocus-421-r7 — fix round 2 on round 5 (the human's rulings R1-R7)

- **Queue item:** unqueued here: the lead's ADR-421 refocus drafting (the lead writes DECISIONS and ROADMAP).
- **Why:** Six critic findings on 588e69fd. (3, 6) CONTRACT §6.1 item 1 had narrowed the close-time regression set
  to "every stage already closed" with no ruling; restored to "every earlier stage", which TEST-PLAN :430 already
  states, so the two oracle documents agree again. (4, 5) r6 added two rules the human never made: the ingest-versus-G3
  parenthetical (I20, decision 20, both G3 cells) and "which session holds 11b's night and `s8-3` is the human's to
  rule" (CONTRACT §6.1, INTEGRATION step 11b). Both are reverted; the questions go to the lead only. (2) INTEGRATION
  §10's GUI row still owned TABLECASTER's Tables tab; marked not in 1.0. TEST-PLAN's CPU-caps line marks E2E-7's
  battery not in 1.0. (1) §8.1 cited CONTRACT §9 item 10 for "without waiting for stage 9", which it does not say;
  the citation now covers only the pinned-commit re-read. ADR-421 releases stage 9 only, but S8 extends round 64's
  shared switch pick (decision 14), absent at round 61: steps 3 and 11 and §8.1 now say whether S8 waits for rounds
  63 and 64 is not ruled. Escalated, not decided.
- **Evidence consulted:** CONTRACT.md §5.6 S7/S8 rows (:628-629), §6.1, §7 G3, I20, §9 item 10 (:948-949);
  INTEGRATION.md header (:19-21), §8.1, §10, §11 steps 3, 10, 11, 11b, §12.1 G3, decisions 14, 18, 20; TEST-PLAN.md
  :395, :430, :442; origin/main versions of CONTRACT §6.1, G3, I20 and INTEGRATION §8.1, steps 3, 10, 11, G3, 20.
- **Alternatives rejected:** making step 11 depend on rounds 63 and 64 (restores a dependency R2 may have released:
  decides the open question); keeping "already closed" as a marked lead reading (the lead has not made that reading);
  adding §10 to the header's superseded list (annotating the row is more precise).
- **Verify:** `./verify fast` exit 0 on the working tree over 588e69fd (total 174 s; 6 gates recorded, 3 skipped:
  sluice_hold, license_audit, choc_patch), committed unchanged as 48ba20a8.
- **Open questions:** (1) for the human: does R2's "today's engine" mean round 61 as built, so S8 waits for or carries
  round 64's shared switch pick, or today's engine plus rounds 63 and 64 without stage 9? Does R6's S7 opening rule
  also need round 63 (unison 9) for the real swarm? (2) for the lead: is R5's "ingest" G3's "import"; which session
  takes step 11b's night and `s8-3` (extend reading (b) or ask). Carried from r6: does S6 build the WT-46 `random`
  slot empty; does step 12 wait for 11b.
