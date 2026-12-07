# 2026-12-06 — ADR-421 A4: Spectral log's corner identity tightened to 4 × 10⁻⁵

**What changed.** DECISIONS.md gains ADR-421 A4 (ruling 30). `specs/SPEC-WAVETABLE.md` WT-F10,
`docs/wavetable/TEST-PLAN.md` (WT-F10's row) and `docs/wavetable/CONTRACT.md` §7 C3b carry Spectral log's corner
identity at 4 × 10⁻⁵ relative magnitude per harmonic. ROADMAP B728's status notes it.

**Why.** The residual click gate (A3, rulings 26 and 27) fails at −70 dB; a Spectral log set inside WT-F10's former
10⁻³ could read about −58 dB at a saw's reset and be refused. The human chose to tighten the spec rather than weaken the
gate's reach.

**Evidence consulted.**
- The click gate's S4 design and its two adversarial critiques (the lead's scratch, not committed): the conflict (FRG-B2)
  and the 4 × 10⁻⁵ arithmetic.
- `s2.wtf10.member` run verbosely on the clean export of the build repo's `3113c6e` (S3's close): Spectral log corner
  identity 5.47 × 10⁻⁸ to 5.78 × 10⁻⁸ on all four corners, whole and fractional frames.
- WT-15's scheme (iii) (its 10⁻³ sweep tolerance) is not built (scheme (ii) is), so it is untouched.

**Verify.** `./verify fast` on this branch before this line was filled in: exit 0, 7 gates recorded, 3 skipped (sluice_hold, license_audit, choc_patch: not checked out here).
