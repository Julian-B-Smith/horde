# Factory wavetables: a stage plan

> **Status:** RULED 2026-12-08 (ADR-428, ROADMAP B736): the stage is approved with twelve categories and genre tags; §6 holds the rulings. Nothing is built. The contents of the two new categories (Bass & growl, Resonance & metal) and their batch order are the lead's proposal, open to overrule. Last verified 2026-12-08.
> **Origin:** horde lead session, 2026-12-08, the human's request to plan a factory-table stage ("let's plan a stage where we think through the major categories of factory table to include, and then how to approach each").
> **Evidence:** horde `origin/main` at `572750cc`; the build repo (horde-wavetable, local only, ADR-385) at `main` `6c4c6b7`, and its branch `lane2-s6b` at `a1f2a7b`. Path keys: `H:` horde at origin/main, `W:` the build repo.
> **Revision:** the proposal after three critics (process weight, consistency, sound design), revised for the human's rulings of 2026-12-08 (ADR-428 T1 to T5).

## 1. Purpose and scope

**Purpose.** Make the factory library's tables: about 112 in twelve categories, all from horde's own formulas, engines, labs and bakes. Each table is made offline by a deterministic maker and gated by WT-47. The human keeps or drops it by ear, in capped batches. The factory patch session then voices its patches from what is kept.

**What it serves.**
- **The human's poll of 2026-12-07 and 2026-12-08** (ADR-424, ADR-428). The keepers start from six SCALPEL sounds; the human hears their bakes, and the good ones enter the factory library. Every table built for the breath-and-flute bench of 2026-11-24 enters it too (the "kit", artifact `QfmCfooaUrM9rfh1sSP8eG`). Breadth follows two commercial wavetable synths the human named, 'more like the latter in scope' (ADR-424); no tracked file names them.
- **ADR-415 ruling 2, in full:** "1.0's factory set stays formulas only (WT-40). The large library comes from more formula tables, among them further vocal-formant tables (the human's s1-3 note), proposed by the lead for the human at S6b, and from the baked blade tables (B709, ADR-406 A1), which go to the library, not WT-40's factory set." This plan is that proposal, widened by the poll.
- **The sound goals and the positioning:** pan flute above all, then ear candy (plinks, blips, breathy whistles); discovery (ideation, recombination, morphing) at professional fidelity. Plus growling bass, organic and metallic resonance, and four genres (T1, §6).

**Not in this stage.**
- **Patches and presets.** These belong to the factory patch session (ADR-406 ruling 3): corner pairings; the kit's noise, chiff, vibrato and frame-envelope settings; which baked presets ship.
- **Engine features the sounds need.** These are the noise Resonator's odd-harmonic mode (B707) and LFO delay and fade-in (B708). Inharmonic partners (the kit's toy piano and music box) use oscillator 2 or 3 at a ratio. 1.0 has three oscillators (ADR-387), and the ratios are set at the factory patch session.
- **The library browser.** It is the GUI session's (ADR-336). Categories and tags here are metadata only.
- **Other sources:**
  - the live random generator: not in 1.0, and its slot is built empty (WT-46);
  - audio import: after 1.0 (ADR-415 ruling 2);
  - wavetable-file import: S6's own.
- **Shipping.** ADR-406 ruling 3 and CONTRACT I21 rule the storage form at the factory patch session ("in a storage form ruled then"), and this plan does not move that.
  - Its proposal for then: frozen spectra in a read-only factory collection, with no plug-in generator code for the new tables.
  - Until then: the tables reach the plug-in as ordinary imported files, through S6's ingest (CONTRACT §3.4). They sit in the human's library, beside the bakes' library files (ADR-406 ruling 3).
- **The FX device (ADR-254):** no change, since it hosts no oscillator.

**Depends on.**

| needs | state (evidence) |
|---|---|
| WT-1 and WT-2: 16 frames × 1,024 harmonics, DC 0, each frame peak-normalised | **Ruled.** No frame-count ruling is recorded, although checkpoint 1 heard S2, which was ADR-415 ruling 1's trigger. ADR-421 A3 still lists "the frame step-versus-ramp listening" as open. Every maker here takes the count as a parameter, except the bake: `W: tools/bake/bake.cpp`'s `write_table_wav` takes exactly 16 frames, and BB-20 (a)'s k0 assumes 16. |
| WT-47's gates | **Built at S1.** `W: tests/s1/table_gates.h` (`gates::table_gates()`) covers DC, band, silence, frames that differ, and WT-F1's static read. `W: core/table/make_table.h` covers WT-2's scale, DC and silence. `bake.cpp` includes neither, and bake-1's NOTES record no WT-47 run, although B709's acceptance requires one. |
| WT-16 (loudness) and WT-20 (polarity) | **Ruled.** WT-16 was built at S2. |
| S6: the library and the ingest | **Not started.** Closes at checkpoint 3. |
| S6b: the eight plug-in tables plus the four-shape table | **On lane 2** (`W: lane2-s6b`). Closes at checkpoint 3. |
| bake-1: three keeper tables | `W: listening/bake-1/tables/*.spectra.json`. Their WAVs are untracked. |
| where the shipped collection lives in code | **Open.** The structure chart's wavetable box asks where recipes and the library live, and its presets box owns the factory and user libraries on disk. Packaging waits on this and on the storage form. |

**Owed by the lead (flagged here, not acted on).**
1. The frame-count ruling, since ADR-415 ruling 1's trigger has been met.
2. At the factory patch session, one clause beside WT-48 for shipped frozen tables. Like WT-48 for the bake, it lists which of WT-40 to WT-47, WT-45's delete rule and CONTRACT §3.3 hold. The expected answers: no rebuild in the plug-in; WT-41's tier does not apply; no unknown-generator report.
   - IC-11 stays, since frozen in-house spectra are not imports.
   - WT-40 and WT-F29 change only if frozen tables join WT-40's own factory set.
3. Outside this stage: `W: tools/bake/bake.cpp:663-675` writes a third-party vendor string into its WAV marker, and its comment names two third-party products; to be fixed in the build repo. The kit wrote a neutral marker.

## 2. The categories

Twelve categories plus the user library, named in horde's words. Curation, motion type and genre are tags, not folders. The genre tags are trance, DnB, dubstep and electro (T1); every table carries at least one, the ones it serves. There are no detune or beating tables, because the swarm is horde's detune.

| # | category | role | approach | target | existing | effort |
|---|---|---|---|---|---|---|
| 1 | Primitives | workhorse shapes, pulse, sync and FM; the level and naming reference | the S6b plug-in generators as they are; 2-3 spectral shape morphs whose middle frames are new shapes | 8 | 5: S6b's four-shape table, Sine → saw, Pulse width sweep, Hard sync 1 → 6, FM index 0 → 8 | S |
| 2 | Partials & combs | drawbar and clean additive tones, harmonic builds, harmonic-locked combs | spectral formulas | 12 | 2: Drawbar registrations, Moving comb | S |
| 3 | Breath & flute | the first goal: pan flutes above all, whistles, breathy bodies | the kit's anchor maker; new specs, no new code | 12 | 4: concert flute, siku, nai, whistle (kit) | M |
| 4 | Plinks, bells & strikes | the second goal: ear candy | the kit's anchor maker; new specs | 12 | 4: toy piano, music box, water drops, bloops (kit) | S-M |
| 5 | Voices | vowels and formant shifts (the swarm makes any of them a choir; talking basses are in Bass & growl, a move the lead's proposal under T1, open to overrule) | the lab's vowel formula with more targets; the formant engine's FOF form only if these sound thin | 10 | 1: Vowel ah → ee | S |
| 6 | Drive & fold | grit, harmonic bloom, saturated basses | a ~50-line node driver over MAW's static curves | 10 | 1: Triangle fold | S |
| 7 | Digital & grit | chip tones, stepped and bit-reduced waves, a noise partner for a corner | small time-domain formulas at ≥ 64 × 2,048 points; MAW's crush | 6 | 0 | S |
| 8 | Ensembles | the keeper bakes (each frame is a swarm member) and tables made for frame spread | bake-1 as it is; Breathing pad from the SCALPEL bench's export; spectral spread tables | 6 | 3: Harmonic stack, Smear and strike, Swarm-linked spread (bake-1) | S |
| 9 | Journeys | discovery: big timbral journeys | 2-4 tables chained from other categories' frames; fixed rolls (T2) | 8 | 0 | S |
| 10 | Bass & growl | complex growling basses: vowel growls, folded and FM bodies, neuro and talking basses | the lab's vowel formula; MAW's static curves driver; small time-domain formulas for FM; no new maker | 12 | 0 | M |
| 11 | Resonance & metal | organic and metallic resonance: resonant peaks, comb and formant bodies, woody and metallic tones | spectral formulas (multi-peak bodies, Partials' combs); the lab's vowel formula; the kit's anchor maker | 10 | 0 | S-M |
| 12 | Reeds, brass & bowed (optional, last) | breadth across instrument families | the kit's anchor maker; specs from published acoustic measurements | 6 | 0 | M |
| — | User library | imports and captures (S6) | — | — | — | — |
| | **total** | | | **112** | **20** | |

**Size.** About 112 tables. 103 of them are frozen data (the nine plug-in generators are code), about 13 MiB as float32 at 16 frames, and four times that at 64 frames.

**Small categories.** A category the human keeps with fewer than about four tables merges into its nearest neighbour.

**1 Primitives.**
- *Make:* smooth morphs whose middle frames are new shapes, for example a skew sweep from triangle to saw. They are spectral formulas in the lab's `g(t, re, im, off)` form (`H: docs/wavetable/lab/wavetable-lab.html:1009-1030`).
- *Not made here:*
  - frozen sync, FM or phase-distortion tables, because the oscillator makes them live: always-on sync with a Hz mode and softness, the asym and bend warp, and the PM matrix with feedback (WT-32 to WT-34, WT-61). Bass & growl's composites are the exception (design rule 4; the lead's proposal under T1, open to overrule);
  - a sub-bump table, because the sub plays one with order, amount and phase controls (SN-2);
  - analog-character variants, because they are a fixed one-pole shaping of a spectrum, which the per-voice filter and the warp approach.

**2 Partials & combs.**
- *Make:*
  - harmonic-count builds at log-spaced counts (1, 2, 3, 4, 6, 8, 12, 16 …);
  - odd-only and even-only builds;
  - octave stacks and tilt sweeps;
  - prime and non-prime harmonic selections, for a metallic colour;
  - every q-th harmonic (the swarm's q-cluster law, `H: reference/swarmdynamics.html:200`);
  - harmonic-locked combs.
- *Risks:*
  - WT-47 refuses only top-heavy frames. A flat spectrum up to harmonic 1,024 keeps −8.3 dB of its energy under 20 kHz at C3 and passes, so check rising tilts and dense high selections.
  - The 1.0 per-voice filter makes plain peaks and sweeps, so keep only shapes locked to the harmonics.

**3 Breath & flute.**
- *Make:* new specs on the kit's maker (`table_db` and `waves_of`, committed to the build repo at step 0, with the existing specs):
  - pan-flute variants: softer, breathier, other registers;
  - one or two overblow tables. A stopped pipe overblows to the 3rd harmonic. The main tables keep the fundamental dominant and leave the register break to these separate tables, so a route into the top frames never jumps pitch.
  - one or two onset-to-settle variants: an attack spectrum in the first frames, then the steady tone. They are the table's half of an onset that belongs to the note.
  - breathy vowel bodies from the Voices formulas.
- *The kit's four tables* enter by the poll and are heard only for their names.
- *Risks:*
  - A table is only the tone. Breath, chiff and vibrato are the patch's: the noise source with B707's odd-harmonic Resonator mode, and B708's LFO delay and fade-in.
  - The kit exists only outside the repos and in the artifact, so step 0 commits it.

**4 Plinks, bells & strikes.**
- *Make:* new specs on the kit's maker. The kit's toy piano and music box are already strike-decay specs, bright at frame 0 and dull at frame 15.
  - strike-decay tables, whose frame axis is time after the strike;
  - plucked strings: pluck-position weighting, with the upper harmonics dying first;
  - a buzzing-bridge pluck: upper harmonics that grow, then decay;
  - glass and mallets;
  - bells: sparse high harmonics of a sub-fundamental at bell-mode ratios. Each is tagged `play:` with the transposition that puts the strike partial on the note.
- *Not made here:* the electric piano, which stays with the live PM matrix (WT-35).
- *Risks:*
  - True inharmonic modes need oscillator 2 or 3 at a ratio, which is the factory patch session's work.
  - A decay table heard as a sweep sounds static, so it is heard with a frame envelope (§3).

**5 Voices.**
- *Make:* the lab's Gaussian-peak vowel formula (as in Vowel ah → ee), with targets from the formant engine's vowel table (`H: reference/formant-pulsar-fof.html:128`):
  - paths through i, e, a, o and u, some gliding and some held in steps;
  - formant shift and bandwidth sweeps;
  - a low-register voice: narrow bandwidth, lowered formants and a tilt (register R, `H: specs/SPEC-FORMANT.md` §4).
- *Second pass, only if needed:* the FOF closed form, in which harmonic n is the grain's transform at n·f0. Build it only if the human hears the first pass as thin or synthetic.
- *Risks:*
  - Formants fixed in harmonic number slide with pitch. See §3's register rule; Hz-sync (WT-32) is the live fixed-formant route.
  - New tables may duplicate the factory vowel.

**6 Drive & fold.**
- *Make:* MAW's static curves (`H: reference/maw/core.js:71-92`, `SHAPERS[i].f(x, shape)`, run under plain node) on a sine in WT-20's polarity. The frame axis is one of:
  - drive, starting at the onset of audible distortion;
  - shape;
  - bias, whose asymmetry adds even harmonics.
- *Not made here:*
  - MAW's noise curve, which draws per cycle;
  - its fold, since Triangle fold exists;
  - its crush, which belongs to Digital & grit.
- *Risks:*
  - WT-47 refuses the harshest frames, so pick ranges that pass.
  - MAW is the FX stage, so keep the count modest.
- *Seeds:* MAW's own seeded RNGs (an LCG for its shards curve, and xorshift32) are named in the recipe.

**7 Digital & grit.**
- *Make:*
  - low-resolution cycles: a shape sampled at 32 or 64 points, at 4 to 8 bits, with frames stepping the bits or the points;
  - MAW's crush;
  - at most two seeded one-cycle noise tables. They let noise blend into a corner, which the separate noise source cannot do inside the morph.
- *Not made here:*
  - LFSR tables: the noise source has an LFSR mode, and its short lengths repeat at the note's pitch (SN-8);
  - STATION tables: STATION is out of 1.0 (ADR-182).
- *Risks:* one-cycle noise buzzes at the note's pitch, and these tables tire the ear.

**8 Ensembles.**
- *Make:*
  - **bake-1's three tables, as they are** (T5 (c)). They are re-baked at BB-13's point only if the human rejects them, although ADR-406 A1's reading called them superseded.
  - **Breathing pad,** from the SCALPEL bench's own wavetable export (`H: reference/scalpel/prototype/scalpel-bench.html:1815-1907`). This needs no engine build. Its law is the bench's, not the clean-room engine's. If the human rejects it, it stays a patch.
  - **Two spread tables:** one timbre whose frames vary slightly (a formant nudge, a small tilt). Frame spread then makes an ensemble while the position stays one sound. Frame spread works under Linear only (WT-22).
- *Risks:*
  - Under BB-20 (a), a bake's members sit at frames k0 … k0+U−1 and the end frames repeat, so a position sweep holds at both ends. The keeper's own frame spread is what plays them. Re-lay them for the library only if the human asks.
  - Bamboo Flute and Rainglass have no blade rows to bake; they enter as patches at the factory patch session (T4).

**9 Journeys.**
- *Make:* two to four tables chained from other categories' frames, each a path that can be named (for example sine → vowel → sync-like → fold).
- *Fixed rolls (T2):*
  - The human rolls and keeps tables in TABLECASTER's own page, at 16 frames, and exports them. The lead runs them through the shared step.
  - A frozen roll is never keyed as `random`: in 1.0 a `random` recipe plays the default table (WT-46).
  - The page renders at 2,048 points (`H: reference/tablecaster/tablecaster.html:198`), so its time-domain engines alias into the spectrum. This is audible only on the lowest notes. Copy an engine out and re-render it at ≥ 64 × only if WT-47 refuses an export or the human hears the aliasing.

**10 Bass & growl** (the lead's proposal under T1, open to overrule).
- *Make:*
  - vowel growls and talking basses: the lab's vowel formula on a bass spectrum, the frames stepping or gliding through vowels;
  - folded bodies: MAW's static curves (category 6's driver) on a sine or on another category's cycle, with drive or fold depth as the frame axis;
  - FM bodies, only where a frame axis does what the live PM matrix cannot (design rule 4): an FM cycle, rendered as a small time-domain formula at ≥ 64 ×, then folded or vowel-shaped, so one table holds the composite;
  - neuro basses: tables whose frames move between those bodies, for position sweeps.
- *Not made here:*
  - detune or beating tables: the swarm is horde's detune, so detuned-saw width comes from the swarm on any table;
  - a sub-bump table (SN-2, as in Primitives).
- *Risks:*
  - The growl's motion is the frame axis, so the frames step evenly (design rule 3) and both end frames work alone.
  - WT-47 refuses the harshest folded and FM frames, so pick ranges that pass, as in Drive & fold.
  - It overlaps Voices and Drive & fold; each table sits in the one category of its main use.

**11 Resonance & metal** (the lead's proposal under T1, open to overrule).
- *Make:*
  - resonant bodies: several fixed peaks at once, locked to the harmonics, which the one per-voice filter cannot make;
  - comb bodies: Partials & combs' harmonic-locked comb formulas, with a peak or a tilt on top;
  - formant bodies: the lab's vowel formula with non-vocal targets (tube, box and plate bodies);
  - woody and metallic tones on the kit's anchor maker, from published measurements cited per table, each mode rounded to its nearest harmonic.
- *Not made here:* inharmonic bell metal. A single-cycle frame holds harmonics only, so inharmonic metal comes from the oscillator's FM and sync on top, or from oscillator 2 or 3 at a ratio (the factory patch session's work).
- *Risks:*
  - The 1.0 per-voice filter makes one plain peak or sweep, so keep only shapes it cannot make.
  - Formants and peaks fixed in harmonic number slide with pitch, as in Voices.
  - It overlaps Partials & combs (clean combs) and Plinks, bells & strikes (strike-decay tables); the tables here are sustained bodies.

**12 Reeds, brass & bowed (optional).**
- *Make:* specs on the kit's maker from published acoustic measurements, cited per table:
  - clarinet-like tones (odd harmonics);
  - double reed;
  - brass that brightens with force;
  - bowed string, from sul tasto to sul ponticello: a bow-position comb with a rising top tilt.
- *Risks:* these sound generic without the patch's vibrato, breath and body, and each spec needs research.
- *When:* made only if time allows before the factory patch session; otherwise after 1.0.

## 3. How tables are made, checked and heard

**Makers.** Each family uses the maker that already exists for it; there is no unified tool.

| maker | categories |
|---|---|
| the kit's anchor maker (Python, run as it is) | 3, 4, 11's woody and metallic tones, 12 |
| spectral formulas in the lab's `g(t, re, im, off)` form | 1, 2, 5, 8's spread tables, 10's vowel growls, 11 |
| a ~50-line node driver over MAW's `SHAPERS` | 6, 7's crush, 10's folded bodies |
| small time-domain formulas, rendered at ≥ 64 × 2,048 points and FFT-truncated to 1,024 harmonics | 7, 10's FM bodies |
| a frame chain over other makers' outputs | 9 |
| the bake's outputs and the SCALPEL bench's export | 8 |
| TABLECASTER's own page (T2) | 9 |

**One shared step.** This is about 50 lines of C++ beside `bake.cpp`, built around existing code. It takes a maker's spectra and:
1. scales each frame (`make_table.h`, WT-2);
2. runs WT-47 (`tests/s1/table_gates.h`, with an engine-free static read);
3. writes the spectra JSON and a 16 × 2,048 float32 listening WAV with a neutral marker.

The new code in the whole stage is this step, the MAW driver, the formulas (a few lines each) and the frame chain.

**Design rules.** These hold by construction, not by checks.
1. **Polarity and phase.** Harmonic 1 takes WT-20's polarity in every table. The kit's tables put it at +sin, so re-made kit tables are negated, as WT-40 did for Sine → saw. Additive and spectral families share one phase law, so a Linear blend of two factory tables (WT-11) keeps its low harmonics.
2. **Frames carry timbre, not level.** WT-2 normalises each frame and WT-16 matches loudness, so the kit's "louder frames stay louder" does not survive. A decay or a swell comes from the patch's envelopes.
3. **One audible idea per table.** The frames move in roughly even perceptual steps: log-spaced counts, drive from the onset of audible distortion, strike frames spaced so the last ones still differ. Both end frames work alone.
4. **Keep an axis only if neither the morph nor a live control makes it.** A plain crossfade between two tables is the corner morph's job (WT-10, WT-11). Sync, soft sync, warp and PM are live (WT-32 to WT-34, WT-61).
5. **One register per table.** Make a low, mid and high set only for a flagship table that the human hears sliding, at most two per category.
6. **About four cyclic tables** across the library, whose frame 15 is near frame 0, for looping position modulation.
7. **Frozen tables are not plug-in generators.** WT-41's 10⁻⁶ tier feeds goldens that a plug-in rebuild must meet. These tables are never rebuilt there, so rendering at ≥ 64 × is their bar. The clause owed at the factory patch session says so, as WT-48 does for the bake.
8. **Every draw comes from a seeded stream,** and a donor's own stream is named in the recipe. No maker reads the wall clock.

**Checks.**

| check | when | action |
|---|---|---|
| WT-47, all of it (`W: tests/s1/table_gates.h`) | every table, at the shared step | refuse, naming the rule |
| names: unique; at most 3 words; never equal, case-folded, to a name on an untracked reference list (compared only with the manifest's name, category and tag fields) | every table | refuse |
| harmonic 1 against WT-20's polarity | every table | flag |
| two runs are byte-identical | a maker's first use | refuse |
| the re-made kit: harmonic levels relative to harmonic 1 within 0.1 dB of those recorded in `kit.js` | once, at step 0 | refuse |

The reference name list is kept apart from horde's `.leakcheck-names`. `private_name_check` scans every tracked file for patterns, so the reference's generic words would turn horde's own specs red. None of these checks judges whether a table is good; the human's ear does.

**Manifest.** It is tracked in the build repo, with one row per table:
- name;
- category;
- recipe: maker, settings and seed;
- axis;
- tags: `workhorse`, `motion:sweep|stepped|cyclic`, `genre:trance|dnb|dubstep|electro` (T1), `play:<hint>`;
- status: kept or dropped.

Git history records when each row changed and in which batch.

**Listening is the acceptance (ADR-197).**
- **Batches:** one page per batch, of at most about 15 items or 20 minutes, level-matched by WT-16.
- **Genre coverage:** each batch page shows how many of its tables carry each genre tag (T1).
- **Every table:** a 4 s frame sweep at C3 (the common reference), with keep / drop / note.
- **One extra clip, only where the sound depends on it:**
  - breath & flute: in its own register, with the kit's breath layer;
  - plinks, bells and strikes: with a frame envelope and an amplitude decay, from C5 up. The kit's renderer does both.
  - spread tables: with frame spread on and off (`W: tools/bake/listen.cpp`).
- **No A/B pair or proxy reading.** The armor's A/B pair and proxy reading fit regressions, not new tables. Siblings play side by side in one batch instead.
- **Offline until S7.** Strikes and breath onsets are judged as played instruments at the factory patch session, because modulation lands after checkpoint 4 (ADR-421 ruling 2, reading (b)).

**Naming.**
- Each name is one to three words in horde's voice, saying what moves or what it sounds like. Names are unique.
- Use numbered siblings only when their axes audibly differ. Bakes keep their horde names.
- No category or tag names SCALPEL or blades, or reads as a choice of engine.
- The lead proposes names; the human renames at any batch.

## 4. Order

**Step 0** (small, no listening):
1. Commit the recovered kit to the build repo: its per-sound specs as path-free JSON, and its maths (`table_db`, `phases`, `waves_of`). Never commit its generator script as it is, because it holds machine paths. Run the leak gate first.
2. Write the shared step.
3. Re-make the kit's eight tables through it and pass the kit-match check.
4. Run bake-1's three tables through WT-47.

| batch | content | items | why here |
|---|---|---|---|
| 1 | Breath & flute | ~12 | the first goal; step 0 proves the maker |
| 2 | Plinks, bells & strikes | ~12 | the second goal; the same maker |
| 3 | Ensembles | ~6 | ruled for checkpoint 3's bake listening (ADR-421 ruling 7) |
| 4 | Bass & growl | ~12 | a stated priority (T1); the MAW driver's first use; this batch and its place are the lead's proposal under T1, open to overrule |
| 5 | Resonance & metal | ~10 | a stated priority (T1); this batch and its place are the lead's proposal under T1, open to overrule |
| 6 | Voices | ~9 | the human's s1-3 request |
| 7 | Primitives, Partials & combs | ~13 | the workhorses; new tables only, since the plug-in tables were heard at S1 and S6b |
| 8 | Drive & fold | ~9 | the most yield for the effort |
| 9 | Digital & grit, Journeys | ~10 | the least weight; rolls the human already chose (T2) need only names |
| 10 | Reeds, brass & bowed | ~6 | optional, last (T1) |

**When** (T3). Each batch goes to the first checkpoint after it is ready, at most two batches per checkpoint. That is likely:
- batches 1 and 2 at checkpoint 2;
- batches 3 and 4 at checkpoint 3;
- batches 5 and 6 at checkpoint 4;
- batches 7 to 10 at the factory patch session.

That is under three and a half hours of listening in all. The work runs offline now, in the lead's lane 3. Each next stage's gate preparation comes first (ADR-421 ruling 1).

**Exit.**
- Every category the human keeps holds tables kept by ear.
- Every kept table passes WT-47 on a clean export of the build repo.
- The manifest holds the verdicts.

The factory patch session then takes over.

## 5. Hygiene

- **In-house only:** horde's own formulas, engines, labs and bakes, plus published acoustic measurements (facts, cited per table). WT-40's provenance rule holds whatever the storage form: nothing is taken, sampled, traced, resynthesised or derived from another product's content, and no third-party table is imported into the factory set (IC-11 stays).
- **Reference renders** that the human exports as a yardstick stay untracked (ADR-424). They are never analysed into tables or used to fit one.
- **No third-party names in tracked files:** not in category, table, tag or file names, the manifest, the specs or commit text. The reference name list, and any notes that paraphrase reference table names, stay untracked.
- **S6b's four-shape table** has a name in horde's records that matches a reference table's name word for word.
  - A display rename touches no recipe id or golden: CONTRACT §3.1 drops `name` from the id, and the goldens hash spectra.
  - So the lead renames it for display (the lead's call, 2026-12-08), no later than checkpoint 3, where S6b closes.
  - Renaming its generator id as well would move its frozen golden. That is the human's call at the same checkpoint.
- **Paths and aliases:** repo-relative paths only; private siblings by alias (ADR-014).

## 6. Rulings (2026-12-08, ADR-428)

1. **T1, the stage and its categories: approved,** with the ten proposed categories and two more, Bass & growl (~12) and Resonance & metal (~10), on the human's words: "I want more aimed at complex growling bass and organic/metallic resonance as well as classic trance and DNB and dubstep and electro sounds". Its terms:
   - a new CONTRACT §5.6 row;
   - run offline by the lead in lane 3, after each next stage's gate preparation, so it never delays a stage's gates;
   - about 112 tables, with curation, motion type and genre (trance, DnB, dubstep, electro) as tags;
   - each listening batch shows its genre coverage;
   - no detune or beating tables, because the swarm detunes;
   - Reeds, brass & bowed optional and last.
2. **T2, fixed rolls: yes.** Tables the human rolls and keeps in TABLECASTER's own page may ship as fixed tables in Journeys; the lead gates the exports, and none is keyed as `random`, which 1.0 plays as the default table (WT-46). ADR-421 ruling 4 and PARKED 25 still keep TABLECASTER's engines out of 1.0.
3. **T3, when the human listens:** at the checkpoints (ADR-421 ruling 1 stands), at most two batches per checkpoint, Ensembles at checkpoint 3; the rest goes to the factory patch session.
4. **T4, Bamboo Flute and Rainglass** (no blade rows to bake, per INTEGRATION.md's note on the demo bank) enter as patches at the factory patch session.
5. **T5, three readings confirmed:**
   - (a) "start the keepers from six" narrows ADR-406 A2's and B709's bake of every corner to the keepers, so the near-duplicate analysis is not built (ADR-406 A3).
   - (b) "Every table built for the bench" means the kit's eight final tables, including the concert flute's, but not its earlier drafts. The concert flute's table enters as it is and is heard only for its name.
   - (c) bake-1's three tables are heard as they are, and re-baked at BB-13's point only if the human rejects them.

**Watch, not a ruling (B736).** Re-including TABLECASTER in 1.0. The human, on T2: "Yes, but if we get on schedule soon I would consider re-including the tablecaster." The lead raises it if the build gets back on schedule.
