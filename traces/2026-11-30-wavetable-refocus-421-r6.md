# wavetable-refocus-421-r6 — fix round 1 on round 5 (the human's rulings R1-R7)

- **Queue item:** unqueued here: the lead's ADR-421 refocus drafting (the lead writes DECISIONS and ROADMAP).
- **Why:** Six critic findings (three issues, each raised twice). (1) I20 and decision 20 said the ingest
  contract's place in 1.0 is unruled, while G3 (ADR-390) already answers import "After 1.0": a pointer to G3 is added
  to both and G3 points back; whether ingest is G3's import, and whether it reopens G3, is left to the human. (2) The
  `random` slot's only generator, TABLECASTER, left 1.0 (R4): §3.1, the S6 row, G2 and INTEGRATION §12.1's G2 line now
  say so; whether S6 still builds the WT-46 slot is escalated, not decided. (3) Reading (b)'s destinations row had no
  checkpoint for its night or `s8-3`: one sentence states none holds them yet and the session is the human's to rule;
  INTEGRATION step 11b's human cell says the same. Whether step 12 waits for 11b is escalated, not changed.
- **Evidence consulted:** CONTRACT.md §3.1 (:411-413), §5.5, §5.6 S6 row, §5.7, §6.1, §7 G2, G3, I18, I20;
  INTEGRATION.md header, §11 steps 10-12, §12.1, decisions 18 and 20; TEST-PLAN.md :272, :288 (G3, consistent,
  unchanged); specs/SPEC-WAVETABLE.md WT-46 (:235, out of scope, read only).
- **Alternatives rejected:** removing the random slot from S6 (needs a ruling; WT-46 still requires it); naming a
  session for the destinations row (invents a rule); adding §12.1 to INTEGRATION's ADR-421 header list (annotating
  the G2 line itself is more precise).
- **Verify:** `./verify fast` exit 0 on the working tree over 64b77d6a (.harness/last-verify.json tree c91f8aa2),
  committed unchanged as 588e69fd.
- **Open questions:** is R5's "ingest" G3's "import", and does it reopen G3; does S6 build the WT-46 `random` slot
  empty, or does it leave 1.0 with TABLECASTER; which session takes the destinations row's night and `s8-3`; does
  INTEGRATION step 12 wait for step 11b. docs/PARKED.md:33 (audio import after 1.0) is out of scope and unchanged.
