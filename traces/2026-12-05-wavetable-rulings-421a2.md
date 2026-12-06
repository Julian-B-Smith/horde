# wavetable-rulings-421a2 — the human's rulings 18 to 24 recorded (ADR-421 A2); B728 note; B730 (FX mailbox items held while FX is paused)

- **Queue item:** B705 / B728 (the wavetable build), S3's gates round and the similarity gate. Branch `wt-rulings-421a2`, off origin/main `a756e756`.
- **What changed:**
  - DECISIONS ADR-421 A2: seven rulings from four polls (2026-12-05), the rejected options, what was built, the lead's readings.
  - ROADMAP: a dated note on B728; B730, the FX mailbox items held while FX is paused (Weir seq 14's mix ramp, the human's to rule; Shriek seq 55's manifest change, a notice).
  - `integrations/maw/notice-d115-detail-amount.md` (Shriek seq 55), committed as filed: a visitor's notice is landed by the resident.
- **Why:** the wavetable repo's records (ANSWERS.md, STAGES P-67 to P-70, the exemption lines) cite "horde ADR-421 A2", which did not exist yet (the final critic of rulings 23 and 24 found the citation pointing at nothing).
- **Evidence consulted:** the four polls' questions and options (this session's transcript); horde-wavetable `lead-p65` at `2e4abc1` (ANSWERS.md, STAGES.md P-67 to P-70, tools/similarity_exemptions.txt, traces 2026-12-05); its `./verify` (329 registered, 305 passed, 16 skipped, 8 failed: the builder's F-1 to F-4); the three final critics (wf_fc7e60ab-9fd); integrations/weir/response-fx-adapter.md; the Shriek notice.
- **Review:** each ruling's work went through an adversarial critic before it was recorded here; ruling 22's critic broke the first copy-check wrapper and showed the FFT premise wrong (hence 23); ruling 24's first ladder failed its critic as a copy and was discarded.
- **Alternatives rejected:** listed in the ADR per ruling.
- **Verify:** `nice -n 10 ./verify fast` in this worktree: exit 0, 7 gates recorded, 3 skipped (sluice_hold: no local link in a worktree; license_audit; choc_patch).
- **Owed elsewhere:** horde-wavetable merges `lead-p65` into its main (clean-export verify, fast-forward), runs the hidden-source recipe end to end, and issues lane 1's fix list.
