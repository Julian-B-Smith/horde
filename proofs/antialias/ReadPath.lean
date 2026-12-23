/-
Origin: horde lead session, 2026-12-16 (the human's "yes, try the anti-aliasing proof" and their approval to install
Lean + Mathlib); tracked and wired into ./verify 2026-12-17 (the human: "yes, wire the proof into verify"; ADR-433,
ROADMAP B753). The claim it compiles, the critics' rounds and the 19.4 M-probe check of the built C++ are summarised in
README.md beside this file. tools/lean_proof_check.py compiles this file and pins the model (every `def` and the
statement of every required theorem): a change to either is red until the pin is re-taken on purpose.

What is modelled (horde-wavetable a7a826e, read-only):
  c        = min(20 kHz, 0.45 f_int)            core/level/ladder.h:58 `ceiling_hz`
  ladder   H = 2^k, k = 0..10 (rho = 2, built)  core/level/ladder.h:62-71
  choice   brightest H with H * p <= c, else    core/api/pitch_member.h:129-136 (loop 131-132; `reach` = 1 outside
           silence                                its plant), silence 141-146
  peak p   max of the interval's two ends       pitch_member.h:120-127 (signed: hence the `sign` section)
  WT-5     dark weight raised_cosine(clamp x),  pitch_member.h:147-165; x = (ln f - ln lo) / (ln(c/H) - ln lo),
           bright = 1 - dark                      lo = the bottom of the level's upper third (pitch_member.cpp:18-27)
  a level  holds exactly harmonics 1..H         built_levels.cpp:31-40, real_ifft.h:30-34 (not modelled: taken as the
                                                  meaning of "level H"; the theorems are about harmonic INDICES)
raised_cosine is modelled as sin(pi x / 2)^2 exactly; the build's 10-term Taylor form gives exactly 1.0 at x = 1 in
IEEE double (checked: 1 - rc(1) = 0.0).

Floating-point caveat on the mask (round 2). In the build, the bright weight is 0 at f >= c/H only if x ALSO computes
to >= 1 (then the clamp makes it exactly 1). x compares `ln_inline(f)` against `lnTop_ = std::log(top)`
(pitch_member.cpp:24), two different log implementations, so at f a hair above c/H x can land a few ulps below 1. The
Taylor raised cosine is NOT flat to rounding there: checked in IEEE double, 1 - rc(1 - 2^-52) = 2.2e-16 (and
1 - rc(1 - 4 * 2^-53) = -4.4e-16), so the C++'s `wBright > 0.0` can read the bright level at weight ~2e-16. That is
harmless for a reason this file states as a theorem (`bright_tolerant_band_limit`): x < 1 in float should force
f < (1 + eta) c/H with eta ~ 1e-13 (an estimate from the logs' stated accuracy, not proved), and any eta with (1 + eta) c < f_int/2 (eta < 1/9 at 44.1 kHz) keeps every
harmonic under Nyquist. So the exact-real `wBright_eq_zero` is NOT what protects the float build; the 10/9 margin is.

Model gap at f = 0. Lean's `Real.log 0 = 0`, so the modelled wDark at f = 0 is raisedCos(clamp01(-ln lo / den)),
nonzero when lo < 1; the C++'s ln_inline(0) is about -709 (zero bits give e = -1023), which clamps x to 0. Every
conclusion at f = 0 is n * 0 = 0 < f_int/2, so no theorem's meaning changes, but the weights there are not the build's.
The weight lemmas that state values (`wDark_eq_one`, `wBright_eq_one_below`) need f > 0 (the first by c/H <= f).

The ladder. `choose`, `InLadder`, `choose_spec` and `static_band_limit` model only the built rho = 2 ladder
{2^k, k <= 10}. S3's rho = 2^(1/2) and 2^(1/4) test targets are not covered by `choose`. The (B'), (C) and
`dark_safe_iff` theorems are stated for arbitrary H and H' (and arbitrary admissible H), so they carry over to any
ladder; a figure for another rho is arithmetic on them, not an instantiated theorem.

Not modelled (README.md, "Scope"): PM, the noise column, the loop, sync restarts and tapers, interpolation images,
float32 rounding, floating-point evaluation of the choice itself (one-ulp acceptance, escape 16), time-varying gains,
the spectral spread of frequency motion. Everything is over exact reals.
-/
import Mathlib

open Real

namespace Aliasproof

/-! ## 1. Objects -/

/-- The brightness ceiling c = min(20 kHz, 0.45 · f_int) (ladder.h:58). -/
noncomputable def ceiling (fint : ℝ) : ℝ := min 20000 ((9 / 20 : ℝ) * fint)

/-- The ρ = 2 ladder L = {2^k | k ≤ 10} (ladder.h:62-71 at WT_RHO_STEPS = 1). -/
def InLadder (H : ℕ) : Prop := ∃ k ≤ 10, H = 2 ^ k

/-- The choice scanned from level 2^k down to 2^0: the first (brightest) level with H · p ≤ c; `none` is silence.
The C++ scans up and keeps the last that passes (pitch_member.h:131-132); on a finite ladder the two agree, which is
what `choose_spec` states (the result is admissible and no brighter ladder element is). -/
noncomputable def chooseFrom (c p : ℝ) : ℕ → Option ℕ
  | 0 => if ((2 ^ 0 : ℕ) : ℝ) * p ≤ c then some (2 ^ 0) else none
  | k + 1 => if ((2 ^ (k + 1) : ℕ) : ℝ) * p ≤ c then some (2 ^ (k + 1)) else chooseFrom c p k

/-- WT-4's choice on the built ladder. -/
noncomputable def choose (c p : ℝ) : Option ℕ := chooseFrom c p 10

/-! ## 2. The choice's specification -/

theorem chooseFrom_spec (c p : ℝ) (k : ℕ) :
    (∀ H, chooseFrom c p k = some H →
      (∃ j ≤ k, H = 2 ^ j) ∧ (H : ℝ) * p ≤ c ∧ ∀ j ≤ k, ((2 ^ j : ℕ) : ℝ) * p ≤ c → 2 ^ j ≤ H) ∧
    (chooseFrom c p k = none → ∀ j ≤ k, ¬ ((2 ^ j : ℕ) : ℝ) * p ≤ c) := by
  induction k with
  | zero =>
    refine ⟨fun H hH => ?_, fun hH => ?_⟩
    · simp only [chooseFrom] at hH
      split_ifs at hH with h
      · cases hH
        refine ⟨⟨0, le_rfl, rfl⟩, h, fun j hj _ => ?_⟩
        have : j = 0 := by omega
        subst this; exact le_rfl
    · simp only [chooseFrom] at hH
      split_ifs at hH with h
      intro j hj
      have : j = 0 := by omega
      subst this; exact h
  | succ k ih =>
    refine ⟨fun H hH => ?_, fun hH => ?_⟩
    · simp only [chooseFrom] at hH
      split_ifs at hH with h
      · cases hH
        refine ⟨⟨k + 1, le_rfl, rfl⟩, h, fun j hj _ => Nat.pow_le_pow_right (by norm_num) hj⟩
      · obtain ⟨⟨j0, hj0, rfl⟩, hle, hmax⟩ := ih.1 H hH
        refine ⟨⟨j0, by omega, rfl⟩, hle, fun j hj hjp => ?_⟩
        rcases Nat.lt_or_ge j (k + 1) with hlt | hge
        · exact hmax j (by omega) hjp
        · have : j = k + 1 := by omega
          subst this; exact absurd hjp h
    · simp only [chooseFrom] at hH
      split_ifs at hH with h
      intro j hj hjp
      rcases Nat.lt_or_ge j (k + 1) with hlt | hge
      · exact ih.2 hH j (by omega) hjp
      · have : j = k + 1 := by omega
        subst this; exact h hjp

/-- **The choice's spec.** If it returns `some H`: H is on the ladder, H · p ≤ c, and every ladder element that
also qualifies is no brighter than H (so it is the brightest). If it returns `none` (silence): every ladder element
fails. -/
theorem choose_spec (c p : ℝ) :
    (∀ H, choose c p = some H →
      InLadder H ∧ (H : ℝ) * p ≤ c ∧ ∀ H', InLadder H' → (H' : ℝ) * p ≤ c → H' ≤ H) ∧
    (choose c p = none → ∀ H, InLadder H → ¬ (H : ℝ) * p ≤ c) := by
  obtain ⟨hs, hn⟩ := chooseFrom_spec c p 10
  refine ⟨fun H hH => ?_, fun hH H ⟨j, hj, hHj⟩ => ?_⟩
  · obtain ⟨hl, hle, hmax⟩ := hs H hH
    refine ⟨hl, hle, fun H' ⟨j, hj, hHj⟩ hp => ?_⟩
    subst hHj; exact hmax j hj hp
  · subst hHj; exact hn hH j hj

/-! ## 3. (A) The static band limit -/

theorem ceiling_le (fint : ℝ) : ceiling fint ≤ (9 / 20) * fint := min_le_right _ _

theorem ceiling_pos {fint : ℝ} (hf : 0 < fint) : 0 < ceiling fint :=
  lt_min (by norm_num) (by positivity)

/-- c never reaches Nyquist: c ≤ 0.45 f_int < f_int / 2. -/
theorem ceiling_lt_nyquist {fint : ℝ} (hf : 0 < fint) : ceiling fint < fint / 2 := by
  have := ceiling_le fint; linarith

/-- Any level admissible at p ≥ 0 keeps every harmonic n ≤ H at or under c, so under Nyquist with margin 10/9:
n · p ≤ 0.9 · (f_int / 2). -/
theorem admissible_band_limit {fint p : ℝ} (hf : 0 < fint) (hp : 0 ≤ p) {H : ℕ}
    (hH : (H : ℝ) * p ≤ ceiling fint) {n : ℕ} (hn : n ≤ H) :
    (n : ℝ) * p ≤ ceiling fint ∧ (n : ℝ) * p < fint / 2 ∧ (n : ℝ) * p ≤ (9 / 10) * (fint / 2) := by
  have h1 : (n : ℝ) * p ≤ (H : ℝ) * p := mul_le_mul_of_nonneg_right (by exact_mod_cast hn) hp
  have h2 := ceiling_le fint
  refine ⟨by linarith, by linarith, by linarith⟩

/-- **(A) Static band limit.** For every internal rate f_int > 0 and peak read rate p ≥ 0, if the choice plays level H
then every harmonic n ≤ H has n · p < f_int / 2, with the explicit margin n · p ≤ 0.9 · (f_int / 2). -/
theorem static_band_limit {fint p : ℝ} (hf : 0 < fint) (hp : 0 ≤ p) {H : ℕ}
    (hH : choose (ceiling fint) p = some H) {n : ℕ} (hn : n ≤ H) :
    (n : ℝ) * p < fint / 2 ∧ (n : ℝ) * p ≤ (9 / 10) * (fint / 2) :=
  let h := admissible_band_limit hf hp ((choose_spec _ _).1 H hH).2.1 hn
  ⟨h.2.1, h.2.2⟩

/-! ### Concrete margins (f_int / 2) / c -/

theorem ceiling_44100 : ceiling 44100 = 19845 := by
  unfold ceiling; rw [min_eq_right (by norm_num)]; norm_num

theorem ceiling_48000 : ceiling 48000 = 20000 := by
  unfold ceiling; rw [min_eq_left (by norm_num)]

/-- At 44.1 kHz the margin is exactly 10/9 (182 cents). -/
theorem margin_44100 : (44100 / 2 : ℝ) / ceiling 44100 = 10 / 9 := by
  rw [ceiling_44100]; norm_num

/-- At 48 kHz the margin is exactly 6/5. -/
theorem margin_48000 : (48000 / 2 : ℝ) / ceiling 48000 = 6 / 5 := by
  rw [ceiling_48000]; norm_num

/-! ## 4. (B) Motion inside a control interval -/

/-- **(B) Monotone motion / any motion bounded by the peak.** The level is chosen once per interval for its peak p;
if the instantaneous rate f(t) stays in [0, p] at every t of the interval, every harmonic of the level is under
Nyquist at every t. -/
theorem interval_band_limit {fint p : ℝ} (hf : 0 < fint) (I : Set ℝ) (f : ℝ → ℝ)
    (hpos : ∀ t ∈ I, 0 ≤ f t) (hbound : ∀ t ∈ I, f t ≤ p) {H : ℕ}
    (hH : (H : ℝ) * p ≤ ceiling fint) :
    ∀ t ∈ I, ∀ n : ℕ, n ≤ H → (n : ℝ) * f t < fint / 2 ∧ (n : ℝ) * f t ≤ (9 / 10) * (fint / 2) := by
  intro t ht n hn
  have hHt : (H : ℝ) * f t ≤ ceiling fint :=
    le_trans (mul_le_mul_of_nonneg_left (hbound t ht) (Nat.cast_nonneg H)) hH
  have := admissible_band_limit hf (hpos t ht) hHt hn
  exact ⟨this.2.1, this.2.2⟩

/-- Monotone or antitone motion on [a, b] never exceeds the larger end, so it meets (B)'s hypothesis with
p = max (f a) (f b), the S3 peak (pitch_member.h:127). -/
theorem monotone_le_max_ends {f : ℝ → ℝ} {a b : ℝ}
    (hm : MonotoneOn f (Set.Icc a b) ∨ AntitoneOn f (Set.Icc a b)) :
    ∀ t ∈ Set.Icc a b, f t ≤ max (f a) (f b) := by
  intro t ht
  have ha : a ∈ Set.Icc a b := ⟨le_rfl, ht.1.trans ht.2⟩
  have hb : b ∈ Set.Icc a b := ⟨ht.1.trans ht.2, le_rfl⟩
  rcases hm with hm | hm
  · exact (hm ht hb ht.2).trans (le_max_right _ _)
  · exact (hm ha ht ht.1).trans (le_max_left _ _)

/-- A log-linear glide a · (b/a)^u, u ∈ [0, 1] (the stand-in's glide law, harness/swarm_standin.cpp:126-131) never
exceeds its ends. -/
theorem loglinear_glide_le_max {a b u : ℝ} (ha : 0 < a) (hb : 0 < b) (hu0 : 0 ≤ u) (hu1 : u ≤ 1) :
    a * (b / a) ^ u ≤ max a b := by
  rcases le_total 1 (b / a) with h | h
  · have : (b / a) ^ u ≤ (b / a) ^ (1 : ℝ) := Real.rpow_le_rpow_of_exponent_le h hu1
    rw [Real.rpow_one] at this
    calc a * (b / a) ^ u ≤ a * (b / a) := mul_le_mul_of_nonneg_left this ha.le
      _ = b := by field_simp
      _ ≤ max a b := le_max_right _ _
  · have : (b / a) ^ u ≤ 1 := Real.rpow_le_one (div_nonneg hb.le ha.le) h hu0
    calc a * (b / a) ^ u ≤ a * 1 := mul_le_mul_of_nonneg_left this ha.le
      _ = a := mul_one a
      _ ≤ max a b := le_max_left _ _

/-- **(B') Overshoot.** If the motion may exceed the peak by a factor κ ≥ 0 (f ≤ κ p) and κ · c < f_int / 2, every
harmonic of the level stays under Nyquist. -/
theorem overshoot_band_limit {fint p κ : ℝ} (hκ0 : 0 ≤ κ) (hκc : κ * ceiling fint < fint / 2)
    (I : Set ℝ) (f : ℝ → ℝ) (hpos : ∀ t ∈ I, 0 ≤ f t) (hbound : ∀ t ∈ I, f t ≤ κ * p) {H : ℕ}
    (hH : (H : ℝ) * p ≤ ceiling fint) :
    ∀ t ∈ I, ∀ n : ℕ, n ≤ H → (n : ℝ) * f t < fint / 2 := by
  intro t ht n hn
  have h1 : (n : ℝ) * f t ≤ (H : ℝ) * f t :=
    mul_le_mul_of_nonneg_right (by exact_mod_cast hn) (hpos t ht)
  have h2 : (H : ℝ) * f t ≤ (H : ℝ) * (κ * p) :=
    mul_le_mul_of_nonneg_left (hbound t ht) (Nat.cast_nonneg H)
  have h3 : (H : ℝ) * (κ * p) ≤ κ * ceiling fint := by
    rw [mul_left_comm]; exact mul_le_mul_of_nonneg_left hH hκ0
  linarith

/-- (B')'s condition at 44.1 kHz is exactly κ < 10/9. -/
theorem overshoot_44100_iff (κ : ℝ) : κ * ceiling 44100 < 44100 / 2 ↔ κ < 10 / 9 := by
  rw [ceiling_44100]; constructor <;> intro h <;> linarith

/-- (B')'s condition at 48 kHz is exactly κ < 6/5. -/
theorem overshoot_48000_iff (κ : ℝ) : κ * ceiling 48000 < 48000 / 2 ↔ κ < 6 / 5 := by
  rw [ceiling_48000]; constructor <;> intro h <;> linarith

/-! ## 5. (C) The read as built: WT-5's per-sample mask -/

/-- C.0's raised cosine, exact: (1 - cos πx)/2 = sin²(πx/2) (member/inline_math.h:32-40 evaluates the sin form). -/
noncomputable def raisedCos (x : ℝ) : ℝ := Real.sin (π / 2 * x) ^ 2

/-- The clamp of x to [0, 1] (pitch_member.h:149). -/
noncomputable def clamp01 (x : ℝ) : ℝ := max 0 (min 1 x)

/-- WT-5's darker-neighbour weight at instantaneous rate f, for level H whose range's upper third starts at `lo`
(pitch_member.h:148-150): x = (ln f - ln lo) / (ln (c/H) - ln lo). -/
noncomputable def wDark (c lo : ℝ) (H : ℕ) (f : ℝ) : ℝ :=
  raisedCos (clamp01 ((Real.log f - Real.log lo) / (Real.log (c / H) - Real.log lo)))

/-- The chosen (bright) level's weight (pitch_member.h:164). -/
noncomputable def wBright (c lo : ℝ) (H : ℕ) (f : ℝ) : ℝ := 1 - wDark c lo H f

/-- The mask: at or above the level's own top c / H, the darker weight is exactly 1 and the bright weight exactly 0. -/
theorem wDark_eq_one {c lo f : ℝ} {H : ℕ} (hlo : 0 < lo) (hlotop : lo < c / H) (hf : c / H ≤ f) :
    wDark c lo H f = 1 := by
  have htop : 0 < c / H := hlo.trans hlotop
  have hden : 0 < Real.log (c / H) - Real.log lo := sub_pos.mpr (Real.log_lt_log hlo hlotop)
  have hnum : Real.log (c / H) - Real.log lo ≤ Real.log f - Real.log lo := by
    have := Real.log_le_log htop hf; linarith
  have hx : 1 ≤ (Real.log f - Real.log lo) / (Real.log (c / H) - Real.log lo) := by
    rw [le_div_iff₀ hden]; linarith
  unfold wDark clamp01 raisedCos
  rw [min_eq_left hx, max_eq_right zero_le_one, mul_one, Real.sin_pi_div_two, one_pow]

theorem wBright_eq_zero {c lo f : ℝ} {H : ℕ} (hlo : 0 < lo) (hlotop : lo < c / H) (hf : c / H ≤ f) :
    wBright c lo H f = 0 := by
  unfold wBright; rw [wDark_eq_one hlo hlotop hf]; ring

/-- Below the upper third the bright level plays alone: weight exactly 1 (so the bright branch of (C) is not empty). -/
theorem wBright_eq_one_below {c lo f : ℝ} {H : ℕ} (hlo : 0 < lo) (hlotop : lo < c / H) (hf0 : 0 < f)
    (hf : f ≤ lo) : wBright c lo H f = 1 := by
  have hden : 0 < Real.log (c / H) - Real.log lo := sub_pos.mpr (Real.log_lt_log hlo hlotop)
  have hx : (Real.log f - Real.log lo) / (Real.log (c / H) - Real.log lo) ≤ 0 :=
    div_nonpos_of_nonpos_of_nonneg (by have := Real.log_le_log hf0 hf; linarith) hden.le
  unfold wBright wDark clamp01 raisedCos
  rw [min_eq_right (hx.trans zero_le_one), max_eq_left hx, mul_zero, Real.sin_zero]
  ring

/-- **(C)(i), standalone: the bright level under the mask, with no condition on overshoot.** Whatever the
instantaneous rate f ≥ 0, if WT-5's computed bright weight is nonzero then every harmonic n ≤ H is under Nyquist.
No peak, no κ, no admissibility: the mask alone (weight exactly 0 once f ≥ c/H) does it. Exact reals; for the float
build see `bright_tolerant_band_limit`. -/
theorem bright_band_limit {fint f lo : ℝ} (hfint : 0 < fint) {H : ℕ} (hH1 : 1 ≤ H)
    (hlo : 0 < lo) (hlotop : lo < ceiling fint / H) (hf0 : 0 ≤ f)
    (hw : wBright (ceiling fint) lo H f ≠ 0) :
    ∀ n : ℕ, n ≤ H → (n : ℝ) * f < fint / 2 := by
  have hHpos : (0 : ℝ) < H := by exact_mod_cast hH1
  have hc := ceiling_lt_nyquist hfint
  intro n hn
  -- the bright level plays only below its own top: H f < c
  have hbelow : (H : ℝ) * f < ceiling fint := by
    by_contra hcon
    have hcon := le_of_not_gt hcon
    have : ceiling fint / H ≤ f := by rw [div_le_iff₀ hHpos]; linarith
    exact hw (wBright_eq_zero hlo hlotop this)
  have : (n : ℝ) * f ≤ (H : ℝ) * f := mul_le_mul_of_nonneg_right (by exact_mod_cast hn) hf0
  linarith

/-- **The bright level in the float build.** If the computed weight can be nonzero only while H · f < (1 + η) · c
(x computed below 1 forces f < (1 + η) c/H, η about 1e-13 for the build's two logs), every harmonic n ≤ H is under
Nyquist as long as (1 + η) · c < f_int / 2. At 44.1 kHz that is η < 1/9 (`bright_tolerant_44100_iff`), thirteen
orders of magnitude of slack. -/
theorem bright_tolerant_band_limit {fint f η : ℝ} {H : ℕ} (hf0 : 0 ≤ f)
    (hbelow : (H : ℝ) * f < (1 + η) * ceiling fint) (hη : (1 + η) * ceiling fint < fint / 2) :
    ∀ n : ℕ, n ≤ H → (n : ℝ) * f < fint / 2 := by
  intro n hn
  have : (n : ℝ) * f ≤ (H : ℝ) * f := mul_le_mul_of_nonneg_right (by exact_mod_cast hn) hf0
  linarith

theorem bright_tolerant_44100_iff (η : ℝ) : (1 + η) * ceiling 44100 < 44100 / 2 ↔ η < 1 / 9 := by
  rw [ceiling_44100]; constructor <;> intro h <;> linarith

/-- **(C)(ii), standalone: the darker neighbour.** This is (B') with the factor H'/H, and it uses NO mask and no
weight at all: the darker level is read at whatever weight the mask gives it, and is safe only because H'·f ≤
κ·(H'/H)·c. The mask guards the bright level only; the darker level is masked one level further down, which is why
`masked_read_tight` and `dark_safe_iff` exist. -/
theorem dark_band_limit {fint p f κ : ℝ} {H H' : ℕ} (hH1 : 1 ≤ H)
    (hadm : (H : ℝ) * p ≤ ceiling fint) (hf0 : 0 ≤ f) (hκ0 : 0 ≤ κ) (hfκ : f ≤ κ * p)
    (hκ : κ * ((H' : ℝ) / H) * ceiling fint < fint / 2) :
    ∀ n : ℕ, n ≤ H' → (n : ℝ) * f < fint / 2 := by
  have hHpos : (0 : ℝ) < H := by exact_mod_cast hH1
  intro n hn
  have h1 : (n : ℝ) * f ≤ (H' : ℝ) * f := mul_le_mul_of_nonneg_right (by exact_mod_cast hn) hf0
  have h2 : (H' : ℝ) * f ≤ (H' : ℝ) * (κ * p) := mul_le_mul_of_nonneg_left hfκ (Nat.cast_nonneg _)
  -- H' κ p = κ (H'/H) (H p) ≤ κ (H'/H) c
  have h3 : (H' : ℝ) * (κ * p) = κ * ((H' : ℝ) / H) * ((H : ℝ) * p) := by
    field_simp
  have h4 : κ * ((H' : ℝ) / H) * ((H : ℝ) * p) ≤ κ * ((H' : ℝ) / H) * ceiling fint :=
    mul_le_mul_of_nonneg_left hadm (by positivity)
  linarith

/-- **(C) The masked read, restated with real hypotheses.** The conjunction of `bright_band_limit` (which needs
none of hadm, hκ0, hfκ, hκ) and `dark_band_limit` (which needs no mask, lo or weight); kept as one statement because
it is the form the earlier critic asked for.
* H ≥ 1 is admissible at the interval's peak p: H · p ≤ c (the choice, `choose_spec`);
* H' is its darker ladder neighbour (H' = H/2 at ρ = 2; any ratio H/H' = r; H' = 0 is H = 1's silence). The proof
  needs nothing of H' (not even H' ≤ H), so the theorem is stated for every H';
* lo is the bottom of H's WT-5 upper third: 0 < lo < c / H;
* the instantaneous rate is f with 0 ≤ f ≤ κ · p, κ ≥ 0 (in-interval motion, overshoot allowed);
* the weights are the C++'s, computed from f (not assumed).
Conclusion: every harmonic n ≤ H of the bright level with nonzero weight, and every harmonic n ≤ H' of the darker
level, has n · f < f_int / 2, whenever κ · (H'/H) · c < f_int / 2. No hypothesis mentions n, the conclusion's
harmonics, or Nyquist except through c and that one condition on κ. -/
theorem masked_read_band_limit {fint p f κ lo : ℝ} (hfint : 0 < fint) {H H' : ℕ} (hH1 : 1 ≤ H)
    (hadm : (H : ℝ) * p ≤ ceiling fint)
    (hlo : 0 < lo) (hlotop : lo < ceiling fint / H)
    (hf0 : 0 ≤ f) (hκ0 : 0 ≤ κ) (hfκ : f ≤ κ * p)
    (hκ : κ * ((H' : ℝ) / H) * ceiling fint < fint / 2) :
    (wBright (ceiling fint) lo H f ≠ 0 → ∀ n : ℕ, n ≤ H → (n : ℝ) * f < fint / 2) ∧
    (∀ n : ℕ, n ≤ H' → (n : ℝ) * f < fint / 2) :=
  ⟨fun hw => bright_band_limit hfint hH1 hlo hlotop hf0 hw,
   dark_band_limit hH1 hadm hf0 hκ0 hfκ hκ⟩

/-- (C)'s hypotheses are jointly satisfiable with the bright level actually playing (weight 1): at 44.1 kHz, H = 2,
H' = 1, p = f = 1,000 Hz, κ = 1, lo = 5,000 Hz. So (C) is not vacuous. -/
theorem masked_read_nonvacuous :
    ∃ p f κ lo : ℝ, ((2 : ℕ) : ℝ) * p ≤ ceiling 44100 ∧ 0 < lo ∧ lo < ceiling 44100 / ((2 : ℕ) : ℝ) ∧
      0 ≤ f ∧ 0 ≤ κ ∧ f ≤ κ * p ∧ κ * (((1 : ℕ) : ℝ) / ((2 : ℕ) : ℝ)) * ceiling 44100 < 44100 / 2 ∧
      wBright (ceiling 44100) lo 2 f = 1 := by
  have hlotop : (5000 : ℝ) < ceiling 44100 / ((2 : ℕ) : ℝ) := by rw [ceiling_44100]; norm_num
  refine ⟨1000, 1000, 1, 5000, ?_, by norm_num, hlotop, by norm_num, by norm_num, by norm_num, ?_, ?_⟩
  · rw [ceiling_44100]; norm_num
  · rw [ceiling_44100]; norm_num
  · exact wBright_eq_one_below (by norm_num) hlotop (by norm_num) (by norm_num)

/-- **(C) is tight.** For any f_int > 0, any H ≥ 1 and any darker neighbour H', and any κ ≥ 1 with
κ · (H'/H) · c ≥ f_int / 2 (the condition fails, even at equality), there is an admissible configuration in which
the darker level carries weight exactly 1 and its top harmonic n = H' is at or above Nyquist: p = c / H, f = κ · p. -/
theorem masked_read_tight {fint κ lo : ℝ} (hfint : 0 < fint) {H H' : ℕ} (hH1 : 1 ≤ H)
    (hκ1 : 1 ≤ κ) (hlo : 0 < lo) (hlotop : lo < ceiling fint / H)
    (hκ : fint / 2 ≤ κ * ((H' : ℝ) / H) * ceiling fint) :
    let p := ceiling fint / H
    let f := κ * p
    (H : ℝ) * p ≤ ceiling fint ∧ 0 ≤ f ∧ f ≤ κ * p ∧
      wDark (ceiling fint) lo H f = 1 ∧ fint / 2 ≤ (H' : ℝ) * f := by
  intro p f
  have hHpos : (0 : ℝ) < H := by exact_mod_cast hH1
  have hcpos := ceiling_pos hfint
  have hp0 : 0 ≤ p := by positivity
  refine ⟨?_, by positivity, le_rfl, ?_, ?_⟩
  · show (H : ℝ) * (ceiling fint / H) ≤ ceiling fint
    rw [mul_div_cancel₀ _ hHpos.ne']
  · apply wDark_eq_one hlo hlotop
    show ceiling fint / H ≤ κ * (ceiling fint / H)
    nlinarith
  · show fint / 2 ≤ (H' : ℝ) * (κ * (ceiling fint / H))
    have : (H' : ℝ) * (κ * (ceiling fint / H)) = κ * ((H' : ℝ) / H) * ceiling fint := by
      field_simp
    linarith

/-- The tightness witness's peak p = c/H is not merely admissible for H: at 44.1 kHz with H = 2 the choice actually
PICKS 2 there (c/2 = 9,922.5 Hz; 4 · 9,922.5 > 19,845), so the configuration in `masked_read_tight` is what the C++
plays, not only what it would allow. -/
theorem choose_tight_witness_44100 : choose (ceiling 44100) (ceiling 44100 / 2) = some 2 := by
  unfold choose; simp only [chooseFrom]; rw [ceiling_44100]; norm_num

/-- `masked_read_tight` instantiated at the boundary itself: 44.1 kHz, H = 2, H' = 1, κ = 20/9 (equality), lo =
7,000 Hz (the C++'s own is (c/2)·2^(-1/3) ≈ 7,875 Hz, see `cpp_lo_inside`; any lo in (0, c/2) works). The darker level has weight exactly 1 and
its top harmonic sits at Nyquist. -/
theorem masked_tight_44100 :
    ((2 : ℕ) : ℝ) * (ceiling 44100 / ((2 : ℕ) : ℝ)) ≤ ceiling 44100 ∧
      0 ≤ (20 / 9 : ℝ) * (ceiling 44100 / ((2 : ℕ) : ℝ)) ∧
      (20 / 9 : ℝ) * (ceiling 44100 / ((2 : ℕ) : ℝ)) ≤ (20 / 9 : ℝ) * (ceiling 44100 / ((2 : ℕ) : ℝ)) ∧
      wDark (ceiling 44100) 7000 2 ((20 / 9 : ℝ) * (ceiling 44100 / ((2 : ℕ) : ℝ))) = 1 ∧
      (44100 : ℝ) / 2 ≤ ((1 : ℕ) : ℝ) * ((20 / 9 : ℝ) * (ceiling 44100 / ((2 : ℕ) : ℝ))) :=
  masked_read_tight (fint := 44100) (κ := 20 / 9) (lo := 7000) (H := 2) (H' := 1)
    (by norm_num) (by norm_num) (by norm_num) (by norm_num)
    (by rw [ceiling_44100]; norm_num) (by rw [ceiling_44100]; norm_num)

/-- (C) is sharp: the darker level is safe for every admissible configuration with overshoot ≤ κ **iff**
κ · (H'/H) · c < f_int / 2. -/
theorem dark_safe_iff {fint κ : ℝ} (hfint : 0 < fint) {H H' : ℕ} (hH1 : 1 ≤ H)
    (hκ0 : 0 ≤ κ) :
    (∀ p f : ℝ, (H : ℝ) * p ≤ ceiling fint → 0 ≤ f → f ≤ κ * p →
        ∀ n : ℕ, n ≤ H' → (n : ℝ) * f < fint / 2) ↔
      κ * ((H' : ℝ) / H) * ceiling fint < fint / 2 := by
  have hHpos : (0 : ℝ) < H := by exact_mod_cast hH1
  have hcpos := ceiling_pos hfint
  constructor
  · intro hall
    by_contra hcon
    have hcon := le_of_not_gt hcon
    have := hall (ceiling fint / H) (κ * (ceiling fint / H))
      (by rw [mul_div_cancel₀ _ hHpos.ne']) (by positivity) le_rfl H' le_rfl
    have heq : (H' : ℝ) * (κ * (ceiling fint / H)) = κ * ((H' : ℝ) / H) * ceiling fint := by
      field_simp
    linarith
  · intro hκ p f hadm hf0 hfκ n hn
    have h1 : (n : ℝ) * f ≤ (H' : ℝ) * f := mul_le_mul_of_nonneg_right (by exact_mod_cast hn) hf0
    have h2 : (H' : ℝ) * f ≤ (H' : ℝ) * (κ * p) := mul_le_mul_of_nonneg_left hfκ (Nat.cast_nonneg _)
    have h3 : (H' : ℝ) * (κ * p) = κ * ((H' : ℝ) / H) * ((H : ℝ) * p) := by field_simp
    have h4 : κ * ((H' : ℝ) / H) * ((H : ℝ) * p) ≤ κ * ((H' : ℝ) / H) * ceiling fint :=
      mul_le_mul_of_nonneg_left hadm (by positivity)
    linarith

/-- At ρ = 2 (H' = H/2, so H'/H = 1/2) the (C) condition is κ · c / 2 < f_int / 2; at 44.1 kHz that is
κ < 2 · (22050 / 19845) = 20/9 ≈ 2.22 (1,382 cents). -/
theorem rho2_factor_44100 : 2 * ((44100 / 2 : ℝ) / ceiling 44100) = 20 / 9 := by
  rw [ceiling_44100]; norm_num

theorem rho2_condition_44100 (κ : ℝ) {k : ℕ} (hk : 1 ≤ k) :
    κ * (((2 ^ (k - 1) : ℕ) : ℝ) / ((2 ^ k : ℕ) : ℝ)) * ceiling 44100 < 44100 / 2 ↔ κ < 20 / 9 := by
  have hpow : (((2 ^ (k - 1) : ℕ) : ℝ) / ((2 ^ k : ℕ) : ℝ)) = 1 / 2 := by
    obtain ⟨m, rfl⟩ : ∃ m, k = m + 1 := ⟨k - 1, by omega⟩
    simp only [Nat.add_sub_cancel]
    push_cast
    rw [pow_succ]
    field_simp
  rw [hpow, ceiling_44100]
  constructor <;> intro h <;> linarith

/-! ## 6. The sign of p -/

/-- With p < 0 the signed choice admits the brightest level, 1024, whatever |p| is (pitch_member.h:127 takes the
larger SIGNED end). At |p| = 50 Hz the level's top harmonic sits at 1024 · 50 = 51,200 Hz > 22,050 Hz. This is why
SPEC-ENGINE C.0's clamp (final member frequency = max(0, ·)) is load-bearing for (A). -/
theorem negative_peak_admits_1024 :
    choose (ceiling 44100) (-50) = some 1024 ∧ (1024 : ℝ) * |(-50 : ℝ)| ≥ 44100 / 2 := by
  refine ⟨?_, by norm_num [abs_of_neg]⟩
  -- simp's normal form of the brightest level's test, ((2^10 : ℕ) : ℝ) * (-50) ≤ c
  have h : -(1024 * 50 : ℝ) ≤ ceiling 44100 := by rw [ceiling_44100]; norm_num
  simp [choose, chooseFrom, h]

/-- The robust choice: choose on |p| (an open question in README.md, costs nothing). -/
noncomputable def chooseAbs (c p : ℝ) : Option ℕ := choose c |p|

/-- **(A) for every real p** under the |p| choice: the read rate's magnitude is what reaches the ear. -/
theorem static_band_limit_abs {fint p : ℝ} (hf : 0 < fint) {H : ℕ}
    (hH : chooseAbs (ceiling fint) p = some H) {n : ℕ} (hn : n ≤ H) :
    (n : ℝ) * |p| < fint / 2 ∧ (n : ℝ) * |p| ≤ (9 / 10) * (fint / 2) :=
  static_band_limit hf (abs_nonneg p) hH hn

/-! ## 7. (D) The warp's slope (spec only, S5a) -/

/-- Cauchy–Schwarz: b cos x + a sin x ≤ √(a² + b²). -/
theorem cs_le_sqrt (a b x : ℝ) : b * Real.cos x + a * Real.sin x ≤ Real.sqrt (a ^ 2 + b ^ 2) := by
  have hsq : (b * Real.cos x + a * Real.sin x) ^ 2 ≤ a ^ 2 + b ^ 2 := by
    nlinarith [sq_nonneg (b * Real.sin x - a * Real.cos x), Real.sin_sq_add_cos_sq x]
  calc b * Real.cos x + a * Real.sin x ≤ |b * Real.cos x + a * Real.sin x| := le_abs_self _
    _ = Real.sqrt ((b * Real.cos x + a * Real.sin x) ^ 2) := (Real.sqrt_sq_eq_abs _).symm
    _ ≤ Real.sqrt (a ^ 2 + b ^ 2) := Real.sqrt_le_sqrt hsq

/-- **(D)** WT-34's warp slope 1 + 0.9 (b cos 2πφ + a sin 2πφ) never exceeds WT-36's factor 1 + 0.9 √(a² + b²). -/
theorem warp_slope_le (a b φ : ℝ) :
    1 + 0.9 * (b * Real.cos (2 * π * φ) + a * Real.sin (2 * π * φ)) ≤ 1 + 0.9 * Real.sqrt (a ^ 2 + b ^ 2) := by
  have := cs_le_sqrt a b (2 * π * φ); linarith

/-- And the slope stays ≥ 0.1 (the warp is monotone) once (a, b) is in the unit disc. -/
theorem warp_slope_ge (a b φ : ℝ) (hab : a ^ 2 + b ^ 2 ≤ 1) :
    0.1 ≤ 1 + 0.9 * (b * Real.cos (2 * π * φ) + a * Real.sin (2 * π * φ)) := by
  have h := cs_le_sqrt (-a) (-b) (2 * π * φ)
  have hs : Real.sqrt ((-a) ^ 2 + (-b) ^ 2) ≤ 1 := by
    rw [Real.sqrt_le_one]; nlinarith
  nlinarith

/-- WT-36's peak read rate bounds the warped, synced read rate: slope · r · f ≤ (1 + 0.9 √(a²+b²)) · r_max · f
(restarts excluded). -/
theorem read_rate_le {f r rmax a b φ : ℝ} (hf : 0 ≤ f) (hr : 0 ≤ r) (hrm : r ≤ rmax) :
    (1 + 0.9 * (b * Real.cos (2 * π * φ) + a * Real.sin (2 * π * φ))) * r * f
      ≤ (1 + 0.9 * Real.sqrt (a ^ 2 + b ^ 2)) * rmax * f := by
  have hs := warp_slope_le a b φ
  have hF : 0 ≤ 1 + 0.9 * Real.sqrt (a ^ 2 + b ^ 2) := by positivity
  have hrf : 0 ≤ r * f := mul_nonneg hr hf
  calc (1 + 0.9 * (b * Real.cos (2 * π * φ) + a * Real.sin (2 * π * φ))) * r * f
      = (1 + 0.9 * (b * Real.cos (2 * π * φ) + a * Real.sin (2 * π * φ))) * (r * f) := by ring
    _ ≤ (1 + 0.9 * Real.sqrt (a ^ 2 + b ^ 2)) * (r * f) := mul_le_mul_of_nonneg_right hs hrf
    _ ≤ (1 + 0.9 * Real.sqrt (a ^ 2 + b ^ 2)) * (rmax * f) :=
        mul_le_mul_of_nonneg_left (mul_le_mul_of_nonneg_right hrm hf) hF
    _ = (1 + 0.9 * Real.sqrt (a ^ 2 + b ^ 2)) * rmax * f := by ring

/-! ## 8. Non-vacuity witnesses (round 2: folded in from the critic's check file)

Each main theorem applied to concrete numbers, so none is true only because its hypotheses cannot hold. -/

/-- (A) instance: at 44.1 kHz and p = 1,000 Hz the choice picks 16 (16,000 ≤ 19,845 < 32,000). -/
theorem choose_1000 : choose (ceiling 44100) 1000 = some 16 := by
  unfold choose; simp only [chooseFrom]; rw [ceiling_44100]; norm_num

theorem static_instance : (16 : ℝ) * 1000 < 44100 / 2 ∧ (16 : ℝ) * 1000 ≤ (9 / 10) * (44100 / 2) := by
  have h := static_band_limit (fint := 44100) (by norm_num) (by norm_num) choose_1000 (le_refl 16)
  exact_mod_cast h

/-- `choose_spec`'s silence branch is reached: p = 20,000 Hz at 44.1 kHz (even H = 1 exceeds c = 19,845). -/
theorem choose_silence_20000 : choose (ceiling 44100) 20000 = none := by
  unfold choose; simp only [chooseFrom]; rw [ceiling_44100]; norm_num

/-- (B) instance: a rising glide 1,000 → 1,100 Hz on [0, 1] read from level 16. -/
theorem interval_instance :
    ∀ t ∈ Set.Icc (0 : ℝ) 1, ∀ n : ℕ, n ≤ 16 →
      (n : ℝ) * (1000 + 100 * t) < 44100 / 2 ∧ (n : ℝ) * (1000 + 100 * t) ≤ (9 / 10) * (44100 / 2) :=
  interval_band_limit (p := 1100) (by norm_num) (Set.Icc 0 1) (fun t => 1000 + 100 * t)
    (fun t ht => by nlinarith [ht.1]) (fun t ht => by nlinarith [ht.2])
    (H := 16) (by rw [ceiling_44100]; norm_num)

/-- (B') instance: overshoot κ = 1.05 over a peak of 1,000 Hz, level 16. -/
theorem overshoot_instance :
    ∀ t ∈ Set.Icc (0 : ℝ) 1, ∀ n : ℕ, n ≤ 16 → (n : ℝ) * (1000 + 50 * t) < 44100 / 2 :=
  overshoot_band_limit (p := 1000) (κ := 1.05) (by norm_num) (by rw [ceiling_44100]; norm_num)
    (Set.Icc 0 1) (fun t => 1000 + 50 * t)
    (fun t ht => by nlinarith [ht.1]) (fun t ht => by nlinarith [ht.2])
    (H := 16) (by rw [ceiling_44100]; norm_num)

/-- (C) with real overshoot (f > p): p = 1,000, f = 1,500, κ = 1.5, H = 2, H' = 1, lo = 5,000. -/
theorem masked_overshoot_instance :
    (wBright (ceiling 44100) 5000 2 1500 ≠ 0 → ∀ n : ℕ, n ≤ 2 → (n : ℝ) * 1500 < 44100 / 2) ∧
      (∀ n : ℕ, n ≤ 1 → (n : ℝ) * 1500 < 44100 / 2) :=
  masked_read_band_limit (fint := 44100) (p := 1000) (f := 1500) (κ := 1.5) (lo := 5000) (H := 2) (H' := 1)
    (by norm_num) (by norm_num) (by rw [ceiling_44100]; norm_num) (by norm_num) (by rw [ceiling_44100]; norm_num)
    (by norm_num) (by norm_num) (by norm_num) (by rw [ceiling_44100]; norm_num)

/-- The C++'s lo at ρ = 2, (c/H) · 2^(-1/3) (pitch_member.cpp:22-25: bottom = c/(2H), lnThirdLo = lnTop - ln2/3),
lies strictly inside (0, c/H), so it meets (C)'s `hlo` and `hlotop`. -/
theorem cpp_lo_inside (c : ℝ) (H : ℕ) (hc : 0 < c) (hH : 1 ≤ H) :
    0 < c / H * (2 : ℝ) ^ (-(1 / 3 : ℝ)) ∧ c / H * (2 : ℝ) ^ (-(1 / 3 : ℝ)) < c / H := by
  have hHp : (0 : ℝ) < H := by exact_mod_cast hH
  have hq : 0 < c / H := by positivity
  have h1 : (2 : ℝ) ^ (-(1 / 3 : ℝ)) < 1 := Real.rpow_lt_one_of_one_lt_of_neg (by norm_num) (by norm_num)
  have h0 : 0 < (2 : ℝ) ^ (-(1 / 3 : ℝ)) := by positivity
  exact ⟨by positivity, by nlinarith⟩

end Aliasproof

/-! ## Axioms used by each main theorem -/
#print axioms Aliasproof.choose_spec
#print axioms Aliasproof.static_band_limit
#print axioms Aliasproof.margin_44100
#print axioms Aliasproof.margin_48000
#print axioms Aliasproof.interval_band_limit
#print axioms Aliasproof.monotone_le_max_ends
#print axioms Aliasproof.loglinear_glide_le_max
#print axioms Aliasproof.overshoot_band_limit
#print axioms Aliasproof.overshoot_44100_iff
#print axioms Aliasproof.overshoot_48000_iff
#print axioms Aliasproof.masked_read_band_limit
#print axioms Aliasproof.masked_read_nonvacuous
#print axioms Aliasproof.masked_read_tight
#print axioms Aliasproof.dark_safe_iff
#print axioms Aliasproof.rho2_factor_44100
#print axioms Aliasproof.rho2_condition_44100
#print axioms Aliasproof.negative_peak_admits_1024
#print axioms Aliasproof.static_band_limit_abs
#print axioms Aliasproof.warp_slope_le
#print axioms Aliasproof.warp_slope_ge
#print axioms Aliasproof.read_rate_le
#print axioms Aliasproof.bright_band_limit
#print axioms Aliasproof.bright_tolerant_band_limit
#print axioms Aliasproof.bright_tolerant_44100_iff
#print axioms Aliasproof.dark_band_limit
#print axioms Aliasproof.choose_tight_witness_44100
#print axioms Aliasproof.masked_tight_44100
#print axioms Aliasproof.choose_1000
#print axioms Aliasproof.static_instance
#print axioms Aliasproof.choose_silence_20000
#print axioms Aliasproof.interval_instance
#print axioms Aliasproof.overshoot_instance
#print axioms Aliasproof.masked_overshoot_instance
#print axioms Aliasproof.cpp_lo_inside
