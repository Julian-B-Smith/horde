# 2026-12-06 — Spec round 69: S6's file import and ADR-421 A5 (rulings 31 to 34)

**What changed.** DECISIONS.md gains ADR-421 A5. The wavetable spec, contract, test plan, integration plan and bake
plan carry A1's ruling 8 (file import in 1.0, in S6) as CONTRACT §3.4's ingest contract and the table preset, and rulings
31 to 33; SPEC-ENGINE IF-14 (a) gains one exception for imported wavetables (round 69). Files: `docs/wavetable/CONTRACT.md`,
`specs/SPEC-WAVETABLE.md`, `docs/wavetable/TEST-PLAN.md`, `docs/wavetable/INTEGRATION.md`, `docs/wavetable/BLADE-BAKE.md`,
`specs/SPEC-ENGINE.md`. `ROADMAP.md` B728 gains A5's note (added after #1551, A4, merged, since both edit the same row).

**Why.** Lane 2 finished S6b and waits for S6; S6's brief needs the spec to say what an import is and what a save holds.

**Evidence consulted.**
- The lead's S6 preparation draft and its three reviews (scratch, not committed).
- The spec round's draft, its three critiques (faithfulness, consistency, minimality) and its fix round; the lead settled
  six escalations: the round's number (69: the last spec round is 68, ADR-418), two readings (an import's library play is
  not reported; a preset load writes an imported table the library lacks), TEST-PLAN §4.6's test importer kept before S6
  (Q-2), and stale text the change made false (INTEGRATION's G3 and item 20, BLADE-BAKE's "one exception", SPEC-WAVETABLE's
  scope lines, CONTRACT §7 G2).
- The human's poll answers, 2026-12-06 (each the recommended option).
- Both clean-room repos held horde's current SPEC-ENGINE blob (`a13f6a8`) before this round.
- `engine2/structure/engine-structure.json`'s `spec.blob` moved to the new SPEC-ENGINE (`ea4423d`) after review: IF-14 (a)'s sentence adds no block, slot, edge or §4.2 stage.

**Verify.** `./verify fast` on this branch before this line was filled in: exit 0, 7 gates recorded, 3 skipped (sluice_hold, license_audit, choc_patch: not checked out here); the first run was red only on `engine2_structure_check`'s spec-changed pin, as designed, until the reviewed blob was set.
