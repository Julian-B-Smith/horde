# wavetable-rulings-421a1 — the human's rulings 8 to 17 recorded (ADR-421 A1); SPEC-WAVETABLE WT-16 and WT-F19 amended; B729

- **Queue item:** B705 / B728 (the wavetable build), S2's independent check and S3's click check. Branch `wt-rulings-421a1`, off origin/main `e658f572`.
- **What changed:**
  - DECISIONS ADR-421 A1: ten rulings from five polls (2026-12-01 to 2026-12-04), the faults F-1 to F-4, the rejected options.
  - `specs/SPEC-WAVETABLE.md`: WT-16 (2) takes the peak limit on WT-2's 8,192-point grid (ruling 15 (g)); WT-F19 excepts the middle boundary of a running 2R crossfade (ruling 15 (c)). Both state what the engine already does; no gate changes meaning.
  - ROADMAP B729 (QS-4's blind phase on rich tones, after 1.0) and a dated note on B728.
- **Why:** each change is required by a ruling. The wavetable repo re-takes SPEC-WAVETABLE from this branch.
- **Evidence consulted:** the independent check's two parts (the lead's scratch: two references, the comparisons, the mutant calibration, the audits), the two QS-4 diagnoses and the critic's review between them, SPEC-WAVETABLE WT-14, WT-15, WT-16, WT-36, WT-F19, SPEC-ENGINE PA-3, CONTRACT 1.3, horde-wavetable ANSWERS.md W-1, STAGES.md P-65.
- **Correction to an earlier lead statement:** the two during-sweep WT-F4 cases did discriminate the waiting rule (the `no_wait` plant fires 683 and 466 events), contrary to the re-review finding quoted in the ADR-415 A1 trace.
- **Review:** each finding was put through an adversarial critic before it reached the human; the critic's objections to the first QS-4 diagnosis (mechanism contradicted by a control, glide not swept, no engine-free control at 0.03) were answered by a second diagnosis, which withdrew the first one's mechanism.
- **Alternatives rejected:** listed in the ADR per ruling.
- **Verify:** `nice -n 10 ./verify fast` in this worktree; `mailbox_delivery` prints SKIPPED here (no sibling repos beside a worktree) and is red in the main checkout until the delivery PRs merge.
- **Owed elsewhere:** horde-wavetable re-takes SPEC-WAVETABLE (SOURCES.md), commits ANSWERS.md's rulings, writes the gates for F-1 to F-4 and ruling 17, then issues the fix list to lane 1.
