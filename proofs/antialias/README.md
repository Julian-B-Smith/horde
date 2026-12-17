# The wavetable read path's band limit, proved in Lean

> Origin: horde lead session, 2026-12-16 (the human: "yes, try the anti-aliasing proof", and their approval to
> install Lean + Mathlib); tracked and wired into `./verify` on 2026-12-17 (the human: "yes, wire the proof into
> verify"; ADR-433, ROADMAP B753). Last verified 2026-12-17: `tools/lean_proof_check.py` GREEN, 45 theorems, 28
> required, every one on Lean's three standard axioms only.

`ReadPath.lean` proves facts about **which table level the wavetable member reads**, and so which harmonic
indices a read may carry at a given read rate. It is **not** a proof that horde's output is alias-free (see
"Not covered").

## What it models

The C++ in the builder's repo (horde-wavetable, local, never pushed; ADR-385), pinned at commit `a7a826e`:

| object | Lean | C++ at `a7a826e` |
|---|---|---|
| c = min(20 kHz, 0.45 f_int) | `ceiling` | `core/level/ladder.h:58` |
| ladder 2^k, k ≤ 10 (ρ = 2, the built one) | `InLadder` | `ladder.h:62-71` |
| choice: brightest H with H·p ≤ c, else silence | `choose` | `core/api/pitch_member.h:129-136, 141-146` |
| WT-5 weights from the instantaneous f | `wDark`, `wBright` | `pitch_member.h:147-165`, `pitch_member.cpp:18-27` |
| raised cosine | exact sin(πx/2)² | `member/inline_math.h:32-40` (a Taylor form; equals 1.0 exactly at x = 1 in IEEE double) |

Everything is over exact reals. `choose` models only the built ρ = 2 ladder; `dark_band_limit`, `dark_safe_iff`
and `overshoot_band_limit` are stated for any H and H', so they carry over to other spacings as arithmetic.

## The theorems in plain words

- **`choose_spec`:** the choice returns exactly "the brightest admissible level, or silence".
- **`static_band_limit`:** if the choice plays level H, every harmonic n ≤ H sits under Nyquist with margin
  n·p ≤ 0.9·(f_int/2). The margin is exactly 10/9 at 44.1 kHz and 6/5 at 48 kHz (`margin_44100`,
  `margin_48000`). This is close to definitional: the choice filters on H·p ≤ c.
- **`interval_band_limit`, `monotone_le_max_ends`, `loglinear_glide_le_max`:** pitch motion that stays under the
  interval's peak (any monotone motion, a log-linear glide) stays under Nyquist.
- **`overshoot_band_limit` and the iffs:** an overshoot of the peak by κ is safe exactly when κ·c < f_int/2:
  κ < 10/9 at 44.1 kHz, κ < 6/5 at 48 kHz.
- **`bright_band_limit`:** the brighter level of a crossfade is safe at ANY overshoot, because WT-5's mask gives
  it weight exactly 0 once f ≥ c/H. In float the protection is the 10/9 margin instead
  (`bright_tolerant_band_limit`): the build's two logarithms can leave the weight about 2e-16 above 0 a hair past
  c/H.
- **`dark_band_limit`, `dark_safe_iff`, `masked_read_tight`:** the darker level is safe if and only if
  κ·(H'/H)·c < f_int/2. At ρ = 2 and 44.1 kHz that is κ < 20/9 ≈ 2.22 (`rho2_factor_44100`); at ρ = 2^¼ it would
  be about 1.25 (arithmetic, not a theorem). The bound is exact, and `masked_read_nonvacuous` and
  `choose_tight_witness_44100` show the hypotheses can all hold at once.
- **`negative_peak_admits_1024`, `static_band_limit_abs`:** a negative read rate would pick the brightest level, so
  the engine's clamp at 0 (SPEC-ENGINE C.0) is load-bearing; choosing on |p| removes that dependence.
- **`warp_slope_le`, `warp_slope_ge`, `read_rate_le`:** the warp speeds the read by at most 1 + 0.9·√(a² + b²).

## Not covered

PM and FM, the noise column, feedback loops, sync restarts and tapers, interpolation images (about −70.9 dB on
the H = 1,024 table), float32 storage, time-varying gains, the spectral spread of fast pitch motion, the
floating-point evaluation of the choice itself, and the wavetable lab's JS read (B752 fixes and checks that one
separately). The theorems are about harmonic indices, not a Fourier statement about the output.

The black-box check of the built C++ that went with the proof (19.4 M probes at ρ = 2, 8.6 M more at the finer
spacings, zero harmonics above Nyquist, the controls firing) was run once in scratch on 2026-12-16 and is summarised
in ROADMAP B752; it is not a gate.

## How it is checked

`tools/lean_proof_check.py`, in `./verify fast`, compiles this file with `#print axioms` on every theorem and is
red on a compile error, a `sorry`, any axiom beyond `propext`, `Classical.choice` and `Quot.sound`, a missing
required theorem, or a changed definition or theorem statement (the model pin: a weakened statement compiles
fine, so it is pinned by hash). Its own plants run every time. When the builder's repo is on the machine it also
says whether the modelled C++ files changed since `a7a826e` (advisory).

**Setup on a new machine** (about 3.3 GB for the toolchain, 7.6 GB for Mathlib's cache, outside the repo):

1. Install elan, Lean's toolchain manager: <https://github.com/leanprover/elan>.
2. `elan toolchain install leanprover/lean4:v4.37.0`
3. `python3 tools/lean_proof_check.py --setup` (fills `$HORDE_LEAN_DIR`, default `~/.cache/horde-lean/antialias`).

Without them the gate prints SKIPPED and `.harness/last-verify.json` records a skip, never a pass. Public CI has
neither, so CI runs only the Python half (the model pin, the text guard and their controls).
