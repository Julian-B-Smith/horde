# 2026-12-06 — ADR-421 A3: S3 closed, checkpoint 1 heard, the residual click check ruled

**What changed.** DECISIONS.md gains ADR-421 A3 (rulings 26 to 29). ROADMAP B728's status records S3's close, S2's
cleared check, checkpoint 1's listening and the rulings; B729's status notes that the wavetable's residual check
sidesteps QS-4's blind phase. DECISIONS.md also gains ADR-406 A2 (the bake's library subset), and B709's status notes it. No code in this repo changes.

**Why.** The human heard checkpoint 1's clips (no click heard) and asked for a check that looks at the waveform the
build adds; the lead built it in the wavetable repo and put three questions to the human by poll.

**Evidence consulted.**
- horde-wavetable `main` at `64c7ae0` (S3 closed at `3113c6e`; STAGES' stage table).
- horde-wavetable branch `lead-residual-click`, `97e0071` to `5905e65`: STAGES P-74, P-75; ANSWERS rulings 26 to 28;
  traces `2026-12-06-residual-click-check.md` and `2026-12-06-residual-clips-run.md`; `./verify` GREEN, 336
  registered, 320 passed, 16 skipped, 0 failed.
- The check's first run and its adversarial review (the lead's scratch RESULTS, not committed): Leg 1's residual peak at
  most -115.6 dB of peak on every clip; two judged events, both the spec's level law, on s3-5 at 0.429 s and 3.612 s.
- The human's poll answers, 2026-12-06 (each the recommended option), and their answer on s2-3 in their own words.

**Verify.** `./verify fast` on this branch before this line was filled in: exit 0, 7 gates recorded, 3 skipped (sluice_hold, license_audit, choc_patch: not checked out here).
