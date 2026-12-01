# wavetable-refocus-421-r5 — the human's rulings R1 to R7 brought into the wavetable docs (ADR-421)

- **Queue item:** unqueued: the horde lead's ADR-421 refocus brief, round 5 (the lead records the ADR and row).
- **Why:** the human answered two polls (R1 to R7). R6 rules that S7 waits for S5b, step 8 and step 9, which closes
  round 4's open gap; R7 puts S6c's batch at checkpoint 3, replacing the round-3 "keeps its own batch" rule; R4 takes
  TABLECASTER out of 1.0; R5 makes the oscillator preset tier one table. The lead's readings (a) S6/S6b close at
  checkpoint 3 and (b) checkpoint 4 passes without the modulation destinations are written once, marked, in CONTRACT
  §6.1, with pointers elsewhere. The §5.3 lanes paragraph (BRIEF/QUESTIONS/REPORT, worktrees, T- prefix, merges) was
  removed as lane mechanics.
- **Evidence consulted:** docs/wavetable/CONTRACT.md (header, §3.1, §5.1 to §5.7, §6.1, §7 incl. C3k, G2, G3, I18 to
  I20), docs/wavetable/INTEGRATION.md (header, §1, §5, §6.3, §7.2, §8.1, §8.3, §10, §11, §12), docs/wavetable/TEST-PLAN.md
  (§2.1 CPU line, §2.2 tail, §3, E2E-5, E2E-7, §7), docs/wavetable/BLADE-BAKE.md:139-146, specs/SPEC-WAVETABLE.md
  WT-46, traces/2026-11-30-wavetable-refocus-421-r4.md.
- **Alternatives rejected:** editing every TABLECASTER mention in INTEGRATION §1, §5, §7.2, §8.3 one by one (the file
  already uses a "Superseded in part" note for ADR-406; one note for ADR-421 is smaller); dropping S6's "the random
  slot" and §3.1's `random` id (WT-46 is SPEC-WAVETABLE's, out of scope); amending G3 (not ruled).
- **Verify:** ./verify fast, exit 0, on the edited tree before the step-6 wording tightening; re-run on the committed
  tree 64b77d6a (see the report).
- **Open questions:** CONTRACT §7 G3 still says import is after 1.0 (ADR-390) while R5 leaves ingest's place unruled;
  S6's "the random slot" and §3.1's `random` id with TABLECASTER out; BLADE-BAKE.md:146 still puts BB-F10 at S8;
  TEST-PLAN's §2.1 share list still says "S7 and S8 ... at K = 2" (pre-existing, not from these rulings).
