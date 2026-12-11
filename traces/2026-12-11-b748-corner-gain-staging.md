# 2026-12-11 — B748: corner gain staging (ADR-430); ruling 13 in the wavetable lab

- **Queue item:** ROADMAP B748 (ADR-430). The lab part is done here. The demo items are the GUI session's, routed
  2026-12-11. The human's listen comes after that.
- **Why:** The human: corners "come through at vastly different levels when different FX are on (and often the
  interpolated wavetables are soft or muted)". The poll ruled: fix the blend-gain bug first, then prototype a
  Match-corners button in the demo, matched to the patch's median corner, with drive auto-gain on in the demo only.
  Under Linear the lab gave each published frame its own WT-16 gain and let the read interpolate between them. ADR-421
  A1 ruling 13 rejected that rule: the blend at the frame position takes one gain from the K-weighted Gram matrix.
- **What changed:**
  - `docs/wavetable/lab/wavetable-lab.html`:
    - **wtlib** gains `linGain`, `gramK`, `levelSetOf`, `linBuild` and `linFrac`. The worker's Linear pass moved into
      `linBuild`, and its arithmetic is unchanged.
    - **The worker** caches the same-frame and the next-frame Gram entries per table pair. It publishes q = [E_f, X_f,
      pk_f, g_f] per frame with each Linear set, and counts the frame pairs whose one gain meets the cap or the limit.
    - **The worklet's `levelFor`** turns a Linear set's fractional frame into a read scale s and a frame weight ff'.
      Then s·(B_i + (B_{i+1} − B_i)·ff') = g(f)·((1 − f)C_i + f·C_{i+1}), with E(f) = (1 − f)²E_i + 2f(1 − f)X_i + f²E_{i+1}.
      The peak limit uses the bound (1 − f)pk_i + f·pk_{i+1}. `rdF` multiplies by s, and so does the sync edge.
    - **The page:** the loudness readout shows the one gain at the display frame. `linGainSelfCheck` is runnable from
      Lab switches, and its result goes into the JSON export. A note in "How it is built here" describes the rule.
  - `tools/labharness/wavetable_lab_check.mjs` is new and wired in `./verify fast`. It has a sandbox profile in
    `tools/labharness/sandboxed_node.mjs` (read: docs/wavetable/lab).
- **Cost:** 64 doubles per published Linear set. Per member per block (and per old set in a crossfade): one quadratic,
  one square root and two divisions. Per read: one multiply. The Gram cost is 15·nK multiply-adds per table pair,
  cached by id. There are no new allocations in `process()`.
- **Evidence:**
  - **The harness, on this branch.** 495 positions were judged (f = ¼, ½, ¾ of every frame pair: the eight factory
    tables, a synthetic opposed table and two blends). Every one sits within 1e-3 relative of WT-16's target; the worst
    miss is 1.9e-8 dB. No position has the cap or limit engaged.
  - **The old rule.** It fails 450 of the 495. Its misses halfway between frames, at worst and on average:

    | Case | Worst (dB) | Average (dB) |
    |---|---|---|
    | Hard sync | 2.45 | 2.21 |
    | Pulse | 0.78 | 0.37 |
    | FM | 0.39 | 0.17 |
    | Triangle fold | 0.32 | 0.23 |
    | Moving comb | 0.16 | 0.07 |
    | Vowel | 0.12 | 0.11 |
    | Sine → saw | 0.08 | 0.01 |
    | Drawbar | 0.03 | 0.02 |
    | The synthetic table | 5.43 | 5.43 |
    | Hard sync with the synthetic table | 4.04 | 3.07 |
    | The 4-table blend | 0.28 | 0.17 |

    Ruling 13 measured the engine's rule at 1 to 2.5 dB on Hard sync, which agrees.
  - **The control.** 330 integer-frame reads have max |new − old| = 0, and every one is on target.
  - **The worklet leg.** The lab's real WORKER_SRC and WORKLET_SRC were run on 60 mid-frame reads (4- and 6-point):
    0 fail, worst 1.1e-8 dB. `process()` plays (peak 0.290).
  - **The plants.** Five plants were all caught: the old rule, X dropped, E_{i+1} read as E_i, rdF without s, and
    process() throwing.
  - **One-off checks, not gates** (scratch scripts):
    - The published Linear buffers equal the pre-B748 worker's bit for bit on 11 cases (6,499,680 samples, gains and
      counters).
    - The worklet's `process()` output (3 members, 200 blocks, a held note) has the same hash old and new at frames 1, 8
      and 16. At frame 8.5 it differs, louder (peak 0.241 against 0.185).
    - The demo's `extract_wt` was built into a scratch directory from this lab, and the result parses.
  - **In a browser.** The lab plays, the self-check passes in the page (same numbers), and the page stays usable during
    and after the check.
  - **What the browser test caught.** It caught a slip: an inline `//` comment swallowed the worklet's `this.edge`
    allocation, so `process()` threw and the lab played silence with no console error. The harness's process() leg and
    plant (e) were added for that.
- **Evidence consulted:**
  - DECISIONS ADR-421 A1 (rulings 13 and 18), A2 (ruling 25), A3 (ruling 29); ADR-324 H11; ADR-230 A1; ADR-231;
    GUI-82.
  - SPEC-WAVETABLE WT-3, WT-11, WT-13, WT-16, WT-23 and WT-F10; SPEC-ENGINE OU-2, MO-26 and MO-29.
  - `docs/design/demo/build.py`, `docs/design/gui3/vendor/shriek.manifest.lock.json` and
    `integrations/kiln/manifest-drive.json` (read, not touched).
  - The clean-room engine was not read (ADR-247; ADR-421 A2's separation). The rule was built from WT-16's words.
- **Alternatives rejected:**
  - **Baking g(f) into the published frames.** A frame position is per member (frame spread, ENV 2 → frame), so one
    buffer cannot carry it.
  - **Storing ungained frames and gaining every read.** Integer frames would no longer be bit-identical, and nothing is
    gained by it.
  - **A peak limit from the true interpolated peak.** That costs a pass per pair per rebuild. WT-16's read-time rule
    allows the bound.
- **Verify:** `nice -n 10 ./verify fast` on 9264bdf0 (no local/sluice link): exit 1, 423 s. Every gate is green,
  `wavetable_lab_check` included, except `design_chain_check`: "[coverage] ADR-430: no ledger row and no not_design
  entry". The fix is an ADR-430 entry in `docs/design/design-ledger.json`, which this brief may not touch (the GUI
  session's tree); it is handed to the lead.
- **Review round (two reviews of 3bd61487; the fixes in the next commit):**
  - **The check's skips were decided by the code under test.** Both the page's check and the worklet leg skipped any
    position where linFrac's own counter said the cap or the limit engaged, so a linFrac that over-limited between
    frames turned the check down on itself (the reviewer's plant: 271 of 495 positions skipped, still green). Now the
    check computes the expected gain itself (`linExpect`, `linPeaks`: E from the complex lerp of the weighted corner
    spectra, the peak bound from the corner level sets' top level, then the cap and the limit) and judges every
    position against it, engaged ones at the limited gain, plus the read's peak against 2.6. A new synthetic case (a
    64-harmonic pulse alternating with the saw) engages the limit at 8 integer frames and 15 judged positions, and the
    harness is red if nothing engages. The over-limit fault is now plant (d).
  - **Plant (e) was caught for the wrong reason.** Removing `this.lf` threw in `levelFor` before `process()` ran, and
    any throw counted as caught. The process plant is now the B748 slip itself (`this.edge` never allocated), it is
    caught only by `process()`'s own throw, and any exception outside a plant's assertion is a MISS. Proven by a
    temporary swap (not committed): the old plant (e) and a slice that no longer parses both report MISSED, red.
  - The report's old-rule worst is now |dB| (either way) and its mean is signed; the eleven earlier cases read the
    same numbers (the old rule only ever read low on them). The header's plant (c) now says what the plant does.
  - The page's Linear cycle readout takes the audio's gain and its LIMITED/CAPPED from the published set (linFrac
    between frames, the frame's own gain at one), not from the rendered cycle's exact peak.
  - ADR-430: (a) cites ruling 13's "under Linear" for leaving Spectral log, and records the WT-3 / C6 mismatch;
    (d) is labelled the lead's reading, quoting the option the human chose; (e) says B503 stays queued; the
    "soft or muted" reading names the on-switch fade as its third part.
  - **The harness after the fixes:** 540 positions judged (15 engaged, judged at the limited gain), 0 fail, 0 past
    the peak; the old rule fails 495; control 360 reads at 0; worklet leg 60 of 60 judged, 0 fail; six plants caught.
- **Open questions:**
  - Spectral log's between-frame gain is outside ruling 13 ("under Linear"); WT-3 and CONTRACT §7 C6 disagree on
    whether its frame rule is open.
  - The demo items and the instrument feature are owed (ADR-430 (b), (c)).
  - Readings R1 to R5 are open to overrule.
