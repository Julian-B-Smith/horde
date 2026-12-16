# 2026-12-16 — B752: the wavetable lab's read goes silent above c (the anti-aliasing probe)

**Origin:** the horde lead session, 2026-12-16, on the human's "yes, try the anti-aliasing proof"; delegated by the lead to a
scoped implementer. Based on `origin/main` at `79903691`. ROADMAP B752 records the probe, this fix and the next round's list.

**Why.** The lead's anti-aliasing probe (scratch, read-only on both repos) checked the build repo's S3 read
(horde-wavetable `a7a826e`) black-box over about 28 million probes and found no harmonic played at or above Nyquist; the worst
margin is the claimed 10/9 at 44.1 kHz. It also ran the lab's own `levelFor` over a 0.01-cent rate grid and found the lab
never silent: `kk` started at 0, so H = 1 was admitted at any read rate, and every rate at or over sr/2 played a fundamental
at or over Nyquist (first at 22,050.01 Hz at 44.1 kHz; 360,000 grid rates per spacing and rate). Sync ×16, the warp's slope
(up to 1.9) or syncHz up to 12 kHz reach it at ordinary notes. WT-4 (a level serving rates up to r has H·r ≤ c) and the
C++ member (`core/api/pitch_member.h`, choose(): no level fits → silence; H = 1's darker neighbour is silence) go silent
there. The lab, which the job demo cuts whole at build, diverged from its own spec, so this is a bug fix, not a spec change.

**What changed**
- `docs/wavetable/lab/wavetable-lab.html`, the worklet's `levelFor`: a `sil` factor, 0 when even H = 1 is over c/rr
  (silence), 1 otherwise; in the upper third of H = 1's range it is 1 − the raised cosine WT-5 already computes for every
  other level, so H = 1 fades to weight 0 at c exactly, as the C++'s `wBright` does. It is folded into the read scale
  (`mi[ks] = sc·sil`), so `rdF` and the sync edge's polyBLEP need no new branch (the edge is scaled by the same `mi[k+27]`).
  The kk > 0 path is the same expressions in the same order. `mi[k+8]` (the displayed H) reads 0 when silent; `hOf` (the
  mip ladder's "without FM" marker) returns 0 when nothing fits; the mip readout says "silent, its read rate is over c".
  Review round: the spectrum view shades the whole axis for a silent voice (it shaded nothing before, as `mipLimit`'s 0 also
  meant "no voice"); `mipLimit` now returns null for no voice, and for osc 2 while it is off (its H is not read then, so 0
  there is not silence), and the readout's "silent" is guarded the same way.
- `tools/labharness/wavetable_lab_alias_check.mjs` (new), wired into `./verify fast` after `wavetable_lab_check` (ADR-180
  §1: adding a check is not gated), with its read-only profile in `tools/labharness/sandboxed_node.mjs` (as B748's check).
- ROADMAP B752.

**Deviation from the brief, stated.** The brief asked for everything below c to stay bit-identical AND for silence to be
reached by WT-5's crossfade as the C++ does. Before the fix the lab gave H = 1 full weight up to c (no crossfade on H = 1:
`if(kk>0&&…)`), so mirroring the C++ necessarily changes the band from c·2^(−1/3) to c (15.75 to 19.85 kHz read rate at
44.1 kHz). Everything at or below c·2^(−1/3) is bit-identical; the change is confined to H = 1's upper third and above c.

**Evidence**
- `node tools/labharness/wavetable_lab_alias_check.mjs`: GREEN. 136,304 `levelFor` calls (ρ = 2 and 2^½, c at 44.1, 48 and
  96 kHz, a 1-cent grid from 0.5 Hz to 4·sr plus every level top at ±1, ±4, ±64 ulps): 0 weighed levels with H·rr > c;
  132 of 132 sampled real reads over c exactly 0 (4- and 6-point); H = 1's weight on the C++'s raised cosine at 32,886
  rates, step across c 4.6e-11; process() exactly 0 after block 40 for C7 at sync ×16 and C7 at syncHz 12 kHz with the warp
  at slope 1.9, at 44.1 and 48 kHz, and (review round) C7 at sync ×16 at OS 2 too, since `levelFor`'s c comes from the base
  rate; control: 109,913 of 109,913 below-bound reads bit-identical to the pre-B752 `levelFor`
  (the plant text was checked equal to the old function's source, 818 chars), 559 of 559 below-bound reads audible, C4 at
  sync ×16 plays (peak 0.050 / 0.052). Plants: the pre-B752 `levelFor` red on A (25,626 reads over c), B (132 of 132) and D
  (peaks 1.2e-2 to 1.6e-2 at OS 1, 2.6e-8 and 6.9e-8 at OS 2); a hard cut red on C (step 1.000).
- `node tools/labharness/wavetable_lab_check.mjs`: output byte-identical before and after (`diff` empty).
- Scratch render (not tracked): the real worker and worklet of the old and the new lab, 720 patches (44.1 and 48 kHz;
  factory Hard sync and Pulse; plain unison, sync ×3.2, sync ×16, warp, pitch FM, phase FM; osc 2 off and on; notes 24 to
  108 by 6), 60 blocks each: 680 bit-identical; the 40 that differ are all sync ×16 at notes 84 to 108, nominal read rates
  16,744 to 66,976 Hz, every one over c·2^(−1/3).
- The probe's numbers in B752 (the C++'s 19.4 M + 8.6 M probes, margins, image floors, E1/E2) are the lead's scratch
  CLAIM.md / CHECK.md of 2026-12-16, not tracked in this repo; the critic reproduced them.

**Not done here (B752's next round, not ruled):** WT-36 against PA-4 and the C1 spacing; the H = 1,024 level's −70.9 dB
images; the absolute value of p in the choice; S7's seam obligations (monotone counter, ramp targets as interval ends, `start_voice` on slot
reuse, the build repo's F-2); the lab's FM-aware estimate underestimating (escape 7); whether the Lean proof is tracked. Also seen and not
changed: the lab's brightest level's range bottom is c/(2·H) where the C++'s is top/ρ (they differ at ρ = 2^½ only, notes
under about 19 Hz), and the lab tests H ≤ c/rr where the C++ tests H·rr ≤ c (they can differ by an ulp at a level top;
the check allows 1e-12 relative). The mip ladder does not show H = 1's fade toward silence (its mix field carries only the
darker-level mix).

**The Lean compile (the probe's item 6, finished after the first commit; scratch, not tracked).** The claim compiled in
Lean 4 + Mathlib with no `sorry`, `admit`, `axiom` or `native_decide`; every main theorem depends only on Lean's three
standard axioms; the compile exited 0 with no error or warning. Over exact reals, on the built ρ = 2 ladder: the choice
is exactly "the brightest H with H·p ≤ c, else silence" (proved); every harmonic index of the chosen level stays under
Nyquist with margin 10/9 at 44.1 kHz and 6/5 at 48 for every p ≥ 0 and any in-interval motion bounded by the peak
(monotone motions and log-linear glides proved bounded by their ends); the per-sample WT-5 mask keeps the chosen level safe
under any overshoot; only the darker neighbour can cross Nyquist, and exactly when the overshoot reaches
(H/H')·(fs/2)/c (an iff, 20/9 at 44.1 kHz on ρ = 2, so the bound is tight); the signed choice admits H = 1,024 at
p = −50 Hz, and choosing on the absolute value restores the bound for every real p. Two caveats it states: in float the
build's Taylor raised cosine leaves a weight near 2e-16 just past c/H, so there it is the 10/9 margin, not the mask, that
protects the chosen level; and the ρ = 2^¼ figure of about ×1.25 is arithmetic on the iff, not an instantiated theorem. It
does not cover the float choice, interpolation images, float32 storage, PM, sync, gains, the noise column or the lab.
B752's item 6 is now whether (and where) the proof is tracked; tracking it adds a toolchain, which is a human gate.

**Review round (critic, APPROVE, no must-fix).** Applied: B752 updated with the Lean results (the sketches are no longer
"not machine-checked"; item 6 rewritten); item 1's bound written with fs/2, the sample rate, not f/2; this trace records
the verify result; the silent voice's spectrum shading (above); one OS 2 render in D. Noted, nothing to change here:
B751 is taken by open PR #1585, which also edits ROADMAP.md, so whichever merges second rebuilds ROADMAP.md from main and
re-adds its own row.

**Verify.** `d8a653ca` (the first two commits): `./verify fast` exit 0, total 333 s; the lines for this change, verbatim:
- `roadmap_check: GREEN (787 rows; IN PROGRESS 33, OPEN 279, QUEUED 9, BLOCKED 6, PROPOSED 13, PARKED 18, DONE 277, SUPERSEDED 149, WONTDO 1, UNSTATED 2; 0 GUI rows pending)`
- `test_table_check: GREEN (204 tests — 116 agentic, 88 human; 16 awaiting an oracle; 165 check files declaring WIRED and verified so, 3 declaring UNWIRED and verified so)`
- `wavetable_lab_check: GREEN (540 positions within 0.001, the old rule fails 495, control 0, 6 plants caught)`
- `wavetable_lab_alias_check: GREEN (0 reads over c, 132 silent reads, 4 silent renders, 109913 below-c reads identical to pre-B752, 2 plants caught)`
- `verify: 7 gates recorded, 3 skipped: sluice_hold, license_audit, choc_patch`

The run before it, on `368f2f2e`, exited 1 on one gate only: `roadmap_check: line 7797: B752: 5 cells, want 3` (the
row's "|p|" split its cell; `d8a653ca` spelled it out). The review-round commit's own `./verify fast` is quoted in the PR.
