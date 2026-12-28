# TEST-STANDARD: what earns a test

**Status: ADOPTED 2026-12-08 (ADR-426). Last verified 2026-12-08.** The triage list is its appendix, as ruled that day. Done since: rows HG-23 and HG-24 on
2026-12-24, with ruling 15 (B761; `traces/2026-12-24-blade-5-delete.md` says what was lost). Every change it
makes to an existing check is one of the appendix's 17 rulings, all accepted.

**Origin: horde lead session, 2026-12-08, the human's request for a more judicious, risk-based testing standard.**
The request: "Also I want to start imposing a more stringent standard for testing; I think it's likely at this point that we actually test too rigorously for unreasonable edge cases, and when we find them we probably dedicate too much energy to them. I want to start being more judicious and prioritizing the likelier and higher consequence exceptions so the build can move a little more rapidly through the next stages". Precedent:
ADR-215 (DECISIONS.md:7894), the human's 2026-10-12 version of the same request. Inputs: horde origin/main 572750cc;
horde-wavetable 6c4c6b7 and its recorded ctest log (450 entries); cleanroom-tests a1beeb6; cleanroom-engine 9189fe2.
Revised after three critics (safety, speed, consistency); each defect's disposition is in CRITIQUE-LOG.md.
CRITIQUE-LOG.md, the inventory, std/*.py, size.json, verify-land-6c4c6b7.log and MEMO-architecture are the lead's
scratch harvest, not tracked.

**What "stringent" means.** A stricter bar for what deserves a test, not more tests. ADR-089 says adding a gate
"can only expose [a regression] or cost time" (DECISIONS.md:1088); this standard counts the time as a cost.
Scope: horde, the wavetable build and the clean room. The FX modules' admission gates are the comparison.

## 1. The risk matrix

Rate every check, and every newly found edge case, on two axes before writing anything.

**Likelihood** of the failing condition in use (not of a regression):
- **Normal use.** What a player or host does in ordinary sessions: every knob position a player can reach (armor
  row 6), every sample rate, block size and plugin format, presets, save and load, automation, and every event
  transport an ordinary host uses (raw MIDI including the channel-0 wheel, CLAP notes, note expressions, parameter
  events, MPE). A reachable extreme is normal use, not an edge case (blind-spot-armor.md:72).
- **Plausible misuse.** Reachable but uncommon: two instances, an odd host call order, sustained load, a long
  name, a large patch, a builder breaking its own charter (it happened: horde-wavetable STAGES.md:16).
- **Contrived.** Needs input outside the format spec's legal range, or a construction nobody has produced. "Legal"
  is judged against the spec (clap/events.h), never against what hosts were seen to send: CLAP's key -1 wildcard
  on NOTE_OFF is normal use (tools/hostile_events_check.cpp:569).
- **Promotion.** A failure observed by the human's ear, a host, a user, a sanitizer or an independent check counts
  as normal use. A critic's hypothesis is not an observation. A REPORT that reads bad twice moves up one row.
  Renders from other synths are exempt (section 3, item 3).

**Consequence:**
- **Severe.** The class in section 2, and anything irreversible once pushed.
- **Moderate.** Audible but recoverable: a level error of about 1 dB or more, audible aliasing, wrong latency,
  stereo collapse. Also a dead control, or licence exposure.
- **Minor.** Inaudible or internal: bookkeeping drift, test-tool hygiene, numeric drift below audibility.

| Likelihood \ Consequence | Severe | Moderate | Minor |
| --- | --- | --- | --- |
| **Normal use** | BLOCK | BLOCK | REPORT |
| **Plausible misuse** | BLOCK | REPORT | NOTE ONLY |
| **Contrived** | BLOCK, through the generic guard only | NOTE ONLY | NONE |

- **BLOCK.** A Layer-0 gate: deterministic, and red halts work. Its cadence is separate from its verdict: per
  change, at stage close, at a checkpoint, nightly (horde only) or at release. A nightly or release BLOCK is still
  red on the dashboard and still holds the next close or the release (armor rows 5 and 6 are gates).
- **REPORT.** Layer-E: printed with its number and the reading that counts as bad. It never blocks. It runs at
  stage close, or nightly in horde (the wavetable build and the clean room have no scheduled runner).
- **NOTE ONLY.** One TRIAGE line (section 4) in the stage record, the trace or the ROADMAP row. No test.
- **NONE.** Nothing is written.
- **Contrived × severe.** One check and one plant per guard (the latch, the cap, the sanitizer, the per-format
  round trip). Never a grid of inputs, never a spec round.
- **Did not run** prints as a HOLE, never as a pass or a failure (tools/nightly/freshness.py already does this).

| Cell | Examples (evidence) |
| --- | --- |
| Normal × severe | a parameter missing from the save chain (state_check, traces/2026-07-18-dynamics-surface.md:11); ADR-418 H1-H4, H6 and the AU's uninitialised saves (ADR-418 A1 rulings 8-9); stuck notes after changing K (DECISIONS.md:442); B111, an allocation on the audio thread; the channel-0 wheel that never reached the engine (f4492745); a click on a rich-saw glide (ADR-421 A3 ruling 26); Linear's pre-blend over its CPU share (d07fce0) |
| Normal × moderate | F-1, Linear's blend under WT-16, and F-2, bright aliasing at note start (ADR-421 A1); DT-3's law defects (clean-room item 3); the 29 dead controls behind presentation_check |
| Normal × minor | F-3 and F-4, reads counted twice (counters only); a 1-bit hash move between toolchains (W-2); stale gen_gui3_controls output |
| Plausible × severe | thread-handoff races (tsan_stress_check; B448 B2); Mangle L0007's segfault; save-chunk size (ADR-401); a 59-letter name over the bridge (bridge_utf8_check) |
| Plausible × moderate | Mangle L0009, near-mono at +16.41 dB; Kiln's early residual (ADR-402); copying between lineages (STAGES.md:16) |
| Plausible × minor | the instruction counter under load (ADR-407); sandbox_check's timeout (B692) |
| Contrived × severe | NOTE_ON 32767 or tuning 1e300 (hostile_events_check); B714's first-flush and replay races, with no recorded occurrence: the per-format round trip is their guard |
| Contrived × moderate | BL-12 outside the shipped region (ADR-350) |
| Contrived × minor | WebAssembly knife edges (ADR-287) |

## 2. The severe class (always BLOCK)

These never rate below BLOCK, whatever their likelihood. A contrived input still gets the generic guard.

| Class | Why (evidence) | Guard |
| --- | --- | --- |
| Real-time safety: no allocation, lock or syscall on the audio thread | armor row 1 (blind-spot-armor.md:34); B111 was found by a Linux sanitizer while the Mac probe never fired; clean-room RT-1 (52f3c7e); ADR-215 item 3 | one real-build sanitizer path per engine, with a planted allocation (CONTRACT §6.4). Without the sanitizer toolchain rtsan_check prints SKIPPED, never green (verify:1556-1568), and rtsafety_probe still runs |
| Determinism: the same seed and note order give the same output | the charter's first invariant; B149 (CRITICAL); Mangle L0011 | two renders compared, plus playbook_check's clock and RNG ban; no golden file needed |
| Save, state and migration | armor row 7 (blind-spot-armor.md:40) and its standing rule (:197); ADR-418 H1-H6 and A1 rulings 8-9; state_check's three catches; ADR-401; preset files are untrusted input (blind-spot-armor.md:47) | a round trip per format with restored audio bit-identical, including the uninitialised legs (UNINIT-SAVE, PRE-INIT-RESTORE, AFTER-CLEANUP-RESTORE; au_restore_order_check); parameter ids append-only from the first release (ADR-424 removes the retired blade params before it); a corpus of states from every release, from the first public one on; truncated, empty, future-version and oversized chunks refused without a crash. Migration covers the save versions 1.0 keeps; version 0's fate is open, and legacy sessions are out of scope (blind-spot-armor.md:209) |
| Host crash or hang | armor row 8; B148; Mangle L0007; clap-wrapper's VST3 restartComponent null dereference (ADR-418) | load, save and reload per format; pluginval, auval and clap-validator. ADR-418 A1 ruling 10's windows stay named holes (blind-spot-armor.md:153) |
| NaN, Inf, denormals and finite runaway; audible clicks in normal use | armor rows 3 and 6; ADR-215 item 3; hostile_events' 12 red rows; Mangle L0003's DC pedestal; Scape's Era switch; bb6b815; ADR-218; ADR-421 A3 | a latch with one plant per guard; an output bound under a short fixed-seed fuzz per engine (seconds; the deep fuzz runs nightly in horde); QS-4 on ordinary events at its ratified probe; the residual click gate on glides from S4 (ruling 26) |
| Long-run drift | armor row 5 (blind-spot-armor.md:38) | the 4-hour soak, a BLOCK at release (armor phase 3, :179) that can run nightly on horde main (:207); a named hole until its first run |
| Memory safety | out-of-bounds reads at frame and position extremes; the wavetable build has no ASan or UBSan lane (its CMakeLists.txt:31-44 builds RTSan and TSan only) | the stage's gates built once under the address and undefined sanitizers at every close, with a planted out-of-bounds read |
| Plugin-format load: AU, VST3, CLAP | armor rows 8 and 11; a broken codesign seal makes the DAW skip the plugin with no log line | `codesign --verify --deep` on every install (seconds); each format built, signed, loaded and validated per release candidate |
| Worst-case CPU, by instruction count | armor row 12; WT-3a's catch (d07fce0, then 346273a); B684 (ADR-398 item 2), open | a deterministic count against each stage's share. The timed run is a checkpoint and release acceptance in the human's window (CONTRACT §6.1), not a per-change gate |
| Privacy and identity leaks | irreversible once pushed; B358 | leak_gate and private_name_check in every fast |

## 3. The shape of an oracle

1. **Judge outcomes and invariants, not snapshots:** "silence in gives silence out", "restored audio equals saved
   audio", "two renders are equal". The armor's snapshot-of-the-bug rule (blind-spot-armor.md:64) holds.
2. **Independence beats volume.** In the wavetable build the same-lineage gates caught CPU over its share (WT-3a)
   and one inaudible bit-level change (s1.wt43.member, 8aa53c2). Every law defect in core, F-1 to F-4, came from the
   S2 spec-only independent check (ADR-421 A1). It runs once per checkpoint, starting when the checkpoint's first
   brief issues, since it needs no builder code. Only its BLOCK-cell findings hold a close.
3. **Goldens earn their place in three cases only.** (a) Determinism: render twice, no stored file. (b) Frozen
   artefacts that saved work depends on, compared at coefficient level (WT-43's coefficient tier, within 1e-6 of
   peak on any machine). (c) A port anchor with an independent reason, retired when the port is done: the donor
   engine's blades-off plain-saw render (chart swarm[1]); glide_check's bend-lab goldens, which carry the glide laws
   the human approved by ear (B504, ADR-232).
   Before the first public release, a core fix that moves a golden past the coefficient tier re-freezes it in
   place, with a TRIAGE line naming the moved scenarios. Versioning starts at the first release, since armor row 7
   protects saves "from every horde 2 release".
   Renders from other synths are never a golden, a gate or a test-author input. They stay untracked and are exempt
   from promotion. They are a reported reference, never a gate (ADR-424, 2026-12-08).
4. **Set each tolerance once, from a measured audible or real-world threshold, with a margin both ways** (ADR-089
   condition 2, DECISIONS.md:1098). Examples: -70 dB below peak for a click residual (ADR-421 A3 ruling 27); -90 dB
   below peak for "unchanged between builds" (TRIAGE WT-13), 20 dB inside it. Numeric margins live in the TEST-PLAN
   only: the spec states the requirement and the CONTRACT cites the TEST-PLAN row, so a margin change edits one file.
   A new tolerance registers without a poll. Loosening stays the human's (ADR-089).
5. **One test per behaviour, one plant per failure class.** Grids belong in measurement reports, not gates. The
   exceptions are armor row 4's rate × block grid and row 6's fuzz, which the armor makes gates.
6. **Never trim a vacuity control.** Every gate keeps a plant that must fire and a control that must read zero
   (CONTRACT §6.2). Without one, the clean room's 14.2 passed vacuously until 52f3c7e.

## 4. Edge-case triage protocol

1. **Classify first, in one line, before any other work**, in the stage record, the trace or the ROADMAP row:
   `TRIAGE <id>: <likelihood> x <consequence> -> <treatment> - <evidence>`
   A NOTE or NONE whose consequence could fall in a section-2 class cites one probe on the real build, with a
   must-read-zero control, that rules the severe outcome out. Without it, the default is BLOCK through the generic
   guard. The pitch wheel passed three sessions of tests while it was dead (f4492745).
2. **Act by cell.** BLOCK: write or extend a gate under ADR-089's conditions (calibrated, threshold from
   measurement, a vacuity control, deterministic and cheap, exclusions declared). In the clean room, BLOCK means a
   spec item the test author writes; the lead never writes the test (ADR-247). REPORT: a printed reading with its
   number and the reading that counts as bad. NOTE ONLY: the TRIAGE line is the whole response. NONE: nothing.
3. **Cap the effort.** Test tooling in any cell gets one review round (ADR-215 item 5: "Critic passes are for
   product code, not for test tooling", DECISIONS.md:7929). A BLOCK gate is done when its plant fires, its control
   reads zero on a conforming build and its threshold cites a measured figure. A later finding about a gate's own
   blind spot is a TRIAGE line; another round happens only for a finding that names a player-reachable input in a
   BLOCK cell. REPORT, NOTE and NONE cells get no spec round and no fix round: an ambiguity goes on the next
   checkpoint's batched list, and the TRIAGE line is the record. A NOTE or NONE case never becomes a P-reading.
   Only BLOCK cells, and spec gaps that change the sound, a CPU share or a severe guard, wait for a checkpoint.
4. **A gate that fires on an engine-free conforming reference is a defect in the gate.** The lead pins it: it
   prints PINNED, never green and never blocking, and joins the next checkpoint's batch (precedent: the FX admission
   ledger pinned A11 for two days). A case with an audible consequence goes into the next listening batch as a clip,
   and becomes REPORT only after the human hears nothing (ruling 28 settled two such bursts by ear). Pinning amends
   CONTRACT §6.2's "red halts forward work" for this case only. In the clean room it waits for ADR-247's amendment.
5. **No gates ahead of the thing** (ADR-215 item 6, DECISIONS.md:7930). A gate for a lane or module with no brief
   yet is not written. Hooks already written go live as written when their builder starts; one that fires on the
   independent reference is pinned (item 4).
6. **Chart acceptance lines carry their cell before their box is filled.** NOTE and NONE lines leave the card.
   Migrations read "from the first release's IF-4 version on".
7. **Who decides.**
   - The lead classifies, as a reading the human can overrule.
   - Moving an existing gate to a lower cell, or to a slower cadence, is the human's decision (ADR-089), batched
     per checkpoint, except under a standing delegation the human has ruled (TRIAGE ruling 6).
   - A demotion argued from the risk class carries engine-free risk evidence, never the builder's numbers (ADR-247
     ruling 1; CONTRACT §6.2).
   - Each ruling is recorded as an ADR and a ROADMAP row riding on its work PR (ADR-393 item 2), the wavetable's
     also in STAGES.md. The same PR rewords any spec or acceptance line it touches to "measured (REPORT)".
   - A demoted compiled check keeps its `"$build_dir/<name>"` line in verify's full run with its exit status
     ignored, so tools/sanitize_oracles.sh (:10-17, :33-42) still builds it under ASan and UBSan.
   - The severe class is never rated down. The human's ear outranks any rating, in either direction.
8. **Admission.** A new check enters only as BLOCK (a gate) or REPORT (a printed reading). Finding an edge case is
   not by itself a reason to add a test.

## 5. Budgets and cadence

**Two time budgets, printed by verify itself**, with the machine load beside them and no load condition:
- **Per change:** ctest's "Total Test time (real)" plus the build, the median of the last five runs. Target 120 s.
  Basis: Scape's fast run takes about 2 minutes (Scape CLAUDE.md:132); the kit's rule is "Layer-0: seconds, not
  minutes" (autonomous kit/templates/verify.project:28).
- **Stage close:** every BLOCK and REPORT entry plus the build, on a clean export. Target 30 minutes (Scape's full
  run, Scape CLAUDE.md:145).
- **Now.** horde's fast took 139 s to 505 s over the nine recorded timing files, median 233 s; the latest took
  505 s, gui3_seam 283 s of it (.harness/verify-timings.json). The wavetable build runs 2,367 s of serial ctest on
  every `./verify` (verify-land-6c4c6b7.log, at load 7.46).
- **When over.** An entry recorded over 30 s per change runs at close unless its render can be shortened. If the
  per-change median stays over 120 s through two closes, the lead moves the slowest per-change entries to close.
  Both are cadence moves with a TRIAGE line, under the standing delegation the human rules on (TRIAGE ruling 6).
  Nothing leaves close.

**Cadence changes are skips under ADR-089, so the human rules on them** (TRIAGE rulings 5-7). Each keeps every
gate's verdict at close, but a failure in a moved entry is found later, within the same stage:
- **X1 (wavetable).** Per change, ctest skips the entries labelled `proof` (plants and proofs on the lead's proof
  member) and the `.D.` detector-recall entries: 231 of 450 entries, 2,042.5 of 2,367.1 recorded seconds.
  Everything runs when a change touches tests/, tools/ or harness/, at every close and at every checkpoint.
  CONTRACT §6.1's plants firing in the same run still holds at close; a plant that stops firing is found there.
  Select by the label, not a name pattern: residual.proofs and residual.proofs.P.missed_step carry the label but do
  not end in `.proof` (tests/residual/CMakeLists.txt:30). In the same ruling, ctest runs -j4 under nice with the 37
  CPU entries RUN_SERIAL; verify:322 runs it serially today (CONTRACT §6.5 allows four threads).
- **Records-only rule (horde).** A diff touching only DECISIONS.md, ROADMAP.md, traces/, integrations/,
  specs/*.md, or docs/ outside docs/design/, docs/reports/ and docs/scalpel/ skips fast's five background gates
  (gui3_seam, gui3_browser, sandbox, build_flags, stop_gate; verify:166-171). No such diff touches their subjects.
  Every foreground gate still runs, golden_pin_check included, since B407 moved a pinned golden under docs/**
  unseen (verify:266-272). The rule never applies to CI's sanitize jobs.
- The draft's per-gate path sets (X2) are withdrawn: new machinery on a protected file, and the GUI's path set is
  the GUI session's call (ADR-336).

## 6. What this standard changes, and what it does not

**It amends (TEST-TRIAGE ruling 1, accepted 2026-12-08, ADR-426 A1):**
- ADR-089's delegated half: a new check enters only as BLOCK or REPORT.
- ADR-180 §1 and the charter's Gate wiring text: a REPORT check is wired with a `REPORT: <cadence>` header that
  test_table_check accepts. That is an edit to a gate, so it is the human's.
- ADR-197: blind-spot-armor.md:197 becomes "every default change or parameter ID change" (a new tolerance needs
  no ADR; loosening stays the human's, :67), and ruled cadence skips count as expected in the skip baseline (:70).
- For the wavetable, CONTRACT §6.2's import of ADR-247 ruling 1: a demotion argued from the risk class needs the
  human's ruling plus engine-free risk evidence; and PINNED (section 4, item 4), with ruling 2.
- With rulings 7-9: the charter's `fast` definition (the records-only rule), and SPEC-WAVETABLE WT-43 (the hash
  tier; the pre-release re-freeze). SPEC-WAVETABLE is not on the charter's protected list, but a change to it is
  still a spec change, the human's ruling.

**It does not:**
- weaken, skip, narrow or remove any existing gate on its own authority;
- move a gate because the engine fails it: "a red gate changes the engine, never the gate" (CONTRACT §6.2);
- touch the severe class, ADR-215's safety floor (DECISIONS.md:7922-7924) or ADR-197 as the bar for a release:
  every armor row is a gate or a visible hole before anything ships;
- trim a vacuity control, or replace the human's ears (the listening batch, blind-spot-armor.md:111);
- change anything in the clean room before the human rules on the lead's clean-room recommendation (where the
  engine lives, and who writes its tests).

**Where it is stricter than today** (additions the lead makes under ADR-089, listed so they are seen):
- the wavetable's ASan and UBSan build at every close, with a planted out-of-bounds read;
- `codesign --verify --deep` on every install of a bundle;
- the nightly receipt (tools/nightly/freshness.py) read at session open: a night whose macOS job found no runner
  (2026-12-01, 2026-12-07) is a hole for the two sanitizer jobs that job carries;
- the 1.0 engine's output latch (chart mixer[3]) as an S7 acceptance line, after checking whether CR-15 already
  covers armor row 3;
- before any public build: the new engine's parameter-id lock, state corpus and malformed-chunk refusal;
- still open: horde full's skip records are untested (B672's remainder), and B684's ruled instruction-count gate.

---

# Appendix: TEST-TRIAGE

## TEST-TRIAGE: every inventoried test family, rated against TEST-STANDARD

**Status: ADOPTED 2026-12-08 as the appendix of TEST-STANDARD (ADR-426 A1); all 17 rulings accepted.** A ruled
demotion is a recorded decision, not weakening a gate to make it pass. This list is a snapshot of that date, not a
living document.

**Origin: horde lead session, 2026-12-08, the human's request for a more judicious, risk-based testing standard.**
Companion to TEST-STANDARD.md. Inputs: horde origin/main 572750cc; horde-wavetable 6c4c6b7 and its recorded ctest
log verify-land-6c4c6b7.log (450 entries: 394 passed, 56 skipped, 2,367.1 s serial, load 7.46); cleanroom-tests
a1beeb6; cleanroom-engine 9189fe2. Nothing was built or run: every number comes from a recorded log, a file count
or git. Revised after three critics; CRITIQUE-LOG.md gives each defect's disposition. CRITIQUE-LOG.md, the
inventory, std/*.py, size.json, verify-land-6c4c6b7.log and MEMO-architecture are the lead's scratch harvest, not
tracked.

## How to read the tables

- **L** and **C** are TEST-STANDARD's likelihood (normal, plausible, contrived) and consequence (severe, moderate,
  minor). "control" marks a gate's own vacuity check, rated by the gate it serves.
- **Treatments.** KEEP-BLOCK: the verdict is unchanged (a cadence move is named). NARROW: blocks on part of its
  range, prints the rest. DEMOTE-TO-REPORT: printed and measured, never blocking. RETIRE: deleted.
  RETIRE-WITH-BLADES: deleted when the blade code goes, which the poll puts
  before S7 for the clean-room engine (ADR-424 Q1); h2's blade gates retire in their own round, not tied to S7
  (ADR-424 D7; ADR-424 amends ADR-422, ruling 14). MERGE-INTO x:
  re-pointed to x, then the old copy is deleted. "Deferred list": no change now; one ruling when the legacy shell
  retires (ruling 16).
- **Sizes.** Wavetable: test-side lines by file, ctest entries and recorded seconds (std/wt_rows.py,
  std/wt_lines.py). horde: lines of each gate's main file from size.json (std/hg_totals.py, std/rev_totals.py); they
  undercount helpers and data by the same rule everywhere. Clean room: the inventory's approximate figures.
- **X1** is the wavetable cadence change (TEST-STANDARD section 5): `proof`-labelled and `.D.` entries run at
  close, not per change. "per change" figures below are after X1.

## 1. Wavetable build (horde-wavetable 6c4c6b7)

Paths are horde-wavetable's own; ADRs and rulings are horde's DECISIONS.md.

| Family | Size (lines; entries; s) | Guards | L | C | Caught real bugs? | Cost | Treatment | Evidence |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| WT-1a Test harness: stand-in host, rng, envelope, placement, block split | 2,931; 11; 3.6 | the host every gate renders through | normal | moderate | none in core | 6 s | KEEP-BLOCK | inventory WT 1 |
| WT-1b Harness: S4 frame-position stand-in | 710; 6; 2.8 | what S4's gates render through | normal | moderate | n/a: no S4 code yet | P-80, P-89, P-94, P-95 | KEEP-BLOCK; live as written when S4's builder starts | 7679dab |
| WT-2 Measurement tools and self-tests (alias meter, QS-4, BS.1770, instruction counter) | 990 (+~2,100 vendored); 8; 32.8 | the instruments every gate trusts | normal | moderate | none in core; the counter flaked under load | ADR-407, A1 | KEEP-BLOCK | f7b31cc |
| WT-3a CPU instruments: instruction counts, calibration cell, cpu_sN | 3,761; 32; 131.5 | each stage's share of WT-BUDGET | normal | severe | YES: Linear's pre-blend over its share, redesigned | P-54, P-66 | KEEP-BLOCK; proofs at X1; its entries RUN_SERIAL | d07fce0, 346273a |
| WT-3b CPU idle-floor controls (cache_still, zero_member) | in WT-3a's files; 4; 50.9 | the CPU gate's must-read-zero control | control | severe | n/a (a control) | broke P-22's 1% on the lead's own ideal (P-66) | KEEP-BLOCK at X1 (standard §3.6) | tests/s3/README.md:85-88 |
| WT-4a WT-43 coefficient tier; goldens/ only grows | 1,499; 9; 23.8 | frozen tables and laws never change audibly (within 1e-6 of peak, any machine) | plausible | severe | none: 8aa53c2's catch was the hash tier's (WT-4b) | low | KEEP-BLOCK | tests/s1/goldens.h:1-40 |
| WT-4b WT-43 hash tier (bit-for-bit on one recorded build, judged inside the WT-43 entries) and its ulp_nudge plants | ~170 lines in WT-4a's files; 3 plant entries; 3.0 | a bit-level change to a frozen table | normal (toolchains drift) | minor (1 ULP is inaudible) | one inaudible bit-level change: an unreduced sync-phase fraction (8aa53c2) | ADR-405 rulings 5-6 and A1's re-freeze rules; question W-2; P-6, P-23, P-72 | RETIRE (ruling 8): no reading of it counts as bad | SPEC-WAVETABLE.md:235 (WT-43) |
| WT-5a Table accuracy (WT-41, WT-47, WT-F15, played tables, S6b additions) | 2,142; 45; 127.1 | tables sound as specified | normal | moderate | none in core (findings were in the gates' method) | P-2 to P-4, P-34, P-45, P-47, P-48 | KEEP-BLOCK | inventory WT 5 |
| WT-5b Tolerance feasibility runs (s2 lagrange_*) | 25; 8; 13.3 | that a tolerance can be met | control | minor | n/a | all eight are proofs | KEEP at X1 (close only) | tests/s2/CMakeLists.txt:202 |
| WT-6 Core's FFT held by direct sums | 502; 6; 70.2 | core's FFT against direct DFT sums | plausible | moderate | planted FFT faults that every earlier gate missed read red only here | P-69, put to the human twice | KEEP-BLOCK; proofs at X1. No merge: ruling 23 found nothing else independent holds core's FFT | ADR-421 A2 ruling 23; 2e4abc1 |
| WT-7a Aliasing and level ladders (WT-F1, F2, F16, F17, WT-36, WT-5, S3 seam) | 1,416; 42; 45.6 | audible aliasing and level steps | normal | moderate | not by these gates (F-2 came from the independent check) | 11 adversarial rounds in S3 prep | KEEP-BLOCK; no new grid legs | inventory WT 7 |
| WT-8a Click gates WT-F4 (QS-4 at the ratified probe) | 1,044; 15; 80.9 | no click on moves, law switches, Quantum flips or table changes | normal | severe | none in core | low | KEEP-BLOCK | SPEC-WAVETABLE.md:273 |
| WT-8b WT-F4 (D): QS-4 recall on planted steps | in WT-8a's files; 6; 802.2 (34% of all) | that the click gate can see a 0.05 step | control | severe | n/a (a control; its misses are QS-4's own blind spot, engine-free too) | 795 s in three entries | KEEP-BLOCK at X1 (close), not per change | ADR-421 A1 ruling 17; a028542; 5ca6632 |
| WT-9 Residual click check (fails at -70 dB, reports from -80 dB) | 1,805; 5; 49.9 | a click QS-4 cannot tell from a bright saw's own motion (B729) | normal (glides on rich saws; ADR-232) | severe | n/a: gates from S4 | 7.3 s per change | KEEP-BLOCK from S4, as ruled; "Keep it a report" was rejected | ADR-421 A3 rulings 26-27, A4 ruling 30 |
| WT-10 Determinism, DC, silence and denormals, bounds, reset, RT safety, memory | 2,088; 68; 146.9 | the severe class | normal | severe | none (the reds were plants) | low | KEEP-BLOCK | inventory WT 10 |
| WT-11 Blend law (WT-F10, F7, F20, F6, F18; WT-16 one gain) | 2,223; 32; 187.0 | the blend sounds as specified | normal | moderate | not by these gates (F-1 came from the independent check) | ruling 18 chose 1e-3 over ±1 dB | KEEP-BLOCK, as ruled | ADR-421 A2 ruling 18 |
| WT-12 Read counters and the 'changed' predicate (WT-F24, WT-21, IF-9, WT-14, R-3 (b)) | 547; 18; 5.8 | reads per sample; rebuild only on change | normal | minor: any read that costs CPU is WT-3a's | F-3 and F-4, counter-only, found by the independent check | R-3's seven readings; rulings 15, 19; P-63 | DEMOTE-TO-REPORT at close (ruling 11); WT-F24 reads "measured" | SPEC-WAVETABLE.md:293 |
| WT-13 Tier-1 equivalence with the previous build | 713 (+7.3 MB refs); 22; 14.6 | that a CPU refactor did not change the sound | normal | moderate above -90 dB below peak; minor below | none | ruling 20, read literally, stopped work on 7 references | NARROW (ruling 10): BLOCK above -90 dB below peak, print from -120 dB; plants kept | ADR-421 A2 rulings 20, 25; CONTRACT §5.4 |
| WT-14 Similarity gate and hidden sources | 2,115; 2; 11.8 | builder code is not copied from the lead's references | plausible (it happened: STAGES.md:16) | moderate: gates that share a misreading go blind | no product defect; flagged 8 known copies and 25 units (P-68) | 4 human polls (rulings 21-24); one fix round | DEMOTE-TO-REPORT at close (ruling 11); the per-checkpoint independent check guards against shared misreadings | ADR-421 A2 rulings 21-24 |
| WT-15 Frame-count literal scan and its outcome leg | 582; 3; 44.9 | a frame count changed in only one place | plausible until the count is ruled (ADR-415 ruling 1) | severe (an out-of-bounds read) | none; the refactor it forced risked bit-exactness | P-36, P-38, P-41; two review rounds | close only until the frame-count ruling, then RETIRE (ruling 12): contrived after it, and ASan at close is the generic guard | P-36; ADR-415, A1 ruling 2 |
| WT-16 ./verify's own guards (leak, specs blob, core isolation, NOT-YET, pending, expect_red) | 130; 2; 1.0 | a skip never reads as green; privacy | normal | moderate | YES: stopped skips becoming silent green | seconds | KEEP-BLOCK | inventory WT 16 |
| WT-17 S4 preparation (frame scope, spread, U=9 loudness, the switch, memory, CPU cells, S4 tier-1) | 2,080; 38 (16 skipped); 425.2 | S4's behaviour | normal | moderate | n/a: no S4 code yet | P-76 to P-96 (21 readings) | KEEP-BLOCK; hooks go live as written when S4's builder starts; a hook that fires on the independent reference is PINNED; proofs at X1 | 7679dab |
| WT-18 S6b preparation and lane isolation | 361; 10; 5.2 | lane 2's merge discipline; nothing from lane 2 under core/ or goldens/ | plausible (STAGES.md:16) | moderate | none; 8 review rounds fixed only the checks | 0.4 s per change | KEEP-BLOCK: cheap and quiet now, and review rounds are capped from here | P-52 (2) |
| WT-S Spacing variants (rho2h, rho2q) across S3 and residual | in other rows' files; 55; 87.1 | the candidate spacings while C1 is open | as their parent family | as parent | n/a | 39.1 s per change | at the C1 ruling (ruling 13), the chosen spacing's rows take their parent family's treatment (WT-8a click gates, WT-7a aliasing); the others retire | CONTRACT C1 (docs/wavetable/CONTRACT.md:884) |
| SHARED Proof members, seams, renders | 1,929; n/a; n/a | support | n/a | n/a | n/a | n/a | KEEP (support) | n/a |
| OUT Listening clips, the table baker | 2,008 | not gates | n/a | n/a | n/a | n/a | no change | n/a |
| WT-19 The review loop around the gates (process) | 96 of 186 commits touch tests/, tools/ or harness/; 16 touch core/ | n/a | n/a | n/a | defects in the gates; none in core | S1 11 defects; S2 6 rounds; S3 11; S6b 8 | one review round for test tooling in any cell (standard §4.3) | ADR-215 item 5 |

## 2. horde (origin/main 572750cc)

| Family | Size (lines) | Guards | L | C | Caught real bugs? | Cost | Treatment | Evidence |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| HG-1 Privacy and identity leaks (private_name, binary_hygiene, leak_gate, kit_integrity) | 606 | names and identity in a public repo | plausible | severe (irreversible once pushed) | YES: B358; Sluice lab C17 | cheap and quiet | KEEP-BLOCK | traces/2026-09-28-b337-b338-sluice-lab-round2.md:72 |
| HG-2 Advisory, skipped by default (sluice_hold_check, mailbox_delivery_check) | 879 | held sibling text; mailbox delivery | plausible | moderate | B358, B415, then false positives | skips without local/sluice | KEEP; retirement on the deferred list | B418 |
| HG-3 Agent-process guards (stop_gate, deny_hook, store_logs) | 728 | the agent harness | plausible | moderate | B507 | stop_gate 52 s in fast's background chain | KEEP-BLOCK; stop_gate skipped on records-only diffs (ruling 7) | verify:171 |
| HG-4 Licence, patch and release path | 3,086 | licence exposure; patches for real defects | plausible | severe (patched crashes) | YES: the ADR-204 and ADR-206 exceptions | 29 + 29 + 15 planted controls | KEEP-BLOCK; the control-grid cut on the deferred list | ADR-204, ADR-206, ADR-418 |
| HG-5 Portability and banned APIs | 375 | breaks on other platforms | normal | moderate | YES: B140; M_PI broke CI three times | seconds | KEEP-BLOCK | B140 |
| HG-6 Compiler-flag pin (build_flags_check, 110 targets) | 812 | -ffast-math silently disables NaN checks | plausible | severe | the B454 coverage gap | 42-174 s (137 s latest) | KEEP-BLOCK; skipped on records-only diffs | armor row 11 |
| HG-7 Webview and bridge input safety | 1,240 | sinks, page policy, paste cap, UTF-8 | plausible | severe | YES: 7 non-literal sinks; bridge_utf8 red on 9 rows | 1-3 s each | KEEP-BLOCK | traces/2026-10-07-b446-w3a-gui-webview.md:15 |
| HG-8 Dev-lab server and sandbox | 1,118 | the developer's machine against lab HTML | contrived | severe (the generic guard) | none; timeouts under load | sandbox_check 17-60 s | KEEP-BLOCK; sandbox skipped on records-only diffs (it reads docs/design, docs/reports and docs/scalpel, so those stay outside the records set) | ADR-194; B692 |
| HG-9 Parameter id lock and frozen identity | 1,098 | host-visible ids never change | plausible | severe | none recorded | cheap | KEEP-BLOCK; the new engine gets its own before any public build | inventory HG 9 |
| HG-10 Core state round trip | 2,212 | saved state equals restored state | normal | severe | YES, three times | minimal | KEEP-BLOCK | traces/2026-07-18-dynamics-surface.md:11 |
| HG-11 Undo and history (undo_check; gui_history_check, 874 scenarios) | 3,328 | every control marks history | normal | moderate | YES: B191, B222, both heard by the human | 874 scenarios | KEEP-BLOCK; the sweep cut on the deferred list | tools/undo_check.cpp:37-39 |
| HG-12 Host load and save ordering | 3,838 | H1-H4, H6; the AU's uninitialised legs (ADR-418 A1 ruling 8) | normal | severe | YES: H1-H4, H6 | 15 review rounds | KEEP-BLOCK; ruling 10's windows stay named holes | ADR-418, A1; blind-spot-armor.md:153 |
| HG-13 Audio-thread RT safety (rtsan_check, rtsafety_probe) | 444 | no allocation on the audio thread | normal | severe | YES: B111 (the Linux sanitizer) | rtsan about 1 min | KEEP-BLOCK, both: the probe still runs where rtsan_check prints SKIPPED | traces/2026-09-10-rt-stable-sort.md:4-12; verify:1554-1568 |
| HG-14 Thread-handoff TSan stress | 256 | races between the UI, host and audio threads | plausible | severe | YES: drove B448 B2's redesign | about 5 min of full, and nightly | KEEP-BLOCK (full and nightly) | traces/2026-10-09-b448-b2-thread-handoff.md:1-12 |
| HG-15 Note lifecycle and stuck notes | 1,514 | stuck notes, voice stealing | normal | severe | YES: field reports | seconds | KEEP-BLOCK | DECISIONS.md:442 |
| HG-16 Hostile input and non-finite values | 2,044 | non-finite output, caps; CLAP's legal edge values (key -1 wildcard, keys 0 and 127) | contrived (illegal values); normal (legal edges) | severe | YES: 12 red rows at creation; B148 | sub-second | KEEP-BLOCK, uncut: a cut saves no time | tools/hostile_events_check.cpp:569 |
| HG-17 Sample-rate and block-size independence | 1,044 | behaviour at other rates and block sizes | normal | severe | YES: B151, B382 | seconds | KEEP-BLOCK; the new engine needs the same legs once | B151, B382 |
| HG-18 Legacy swarm JS-parity chain, glide and intent laws | 6,164 | the frozen legacy core; glide_check's bend-lab goldens (chart glide[0]) | contrived (frozen core); normal (glide) | moderate | YES while building | goldens regenerated on every full | KEEP-BLOCK. glide_check and intent_check carry to 1.0, re-pointed at the glide box; parity_floor_check stays; the rest retires with the legacy shell | B504, ADR-232, ADR-224 |
| HG-19 Archived-engine parity (spectra, station, swarmalator) | 1,960 | archived engines | contrived | minor | none | 3 generators plus goldens | KEEP-BLOCK: PARKED 22-23 keep them gated ("removing a gate is a weakening"); only the human reopens that | docs/PARKED.md:29, :31; ADR-182; B330 |
| HG-20 E1 effect cores and FX-rack oracles | 2,900 | the shipping legacy rack's cores | plausible | moderate | partly: combguard was calibrated on a real defect | 16 pinned FAILs | KEEP-BLOCK | traces/2026-09-21-harness-thin-spots.md:58 |
| HG-21 SWARM-FX second CLAP shell (compiled, never tested) | 3 source files, not test lines | nothing | n/a | minor | none | build time | DELETED 2026-12-23 (ADR-436 ruling 3) | docs/PARKED.md entry 21; ADR-179 |
| HG-22 SUB OSC lab and core oracles | 959 | the sub's laws | plausible | minor | six defects during the build | about 1 s | KEEP-BLOCK | PARKED 22 |
| HG-23 h2 composed (blade) engine: parity, divergence flags, patchspace | 8,169 (17 files) | the blade engine | contrived (blades leaving) | minor | YES while building (B325); none as regression guards | 112 commits, the most churned family | RETIRE-WITH-BLADES (ruling 15), after armor rows R1, R3, R5, R6, R10, R11 and S5 are re-pointed | ADR-387; the 2026-12-08 poll |
| HG-24 h2 generic checks (fuzz, soak, rt lint, engine rtsan, rules, enrolment, click detector) | 5,774 (13 files) | general properties whose only subject today is h2 | plausible | severe | earlier finds kept in the fuzz set and the click detector | the fuzz takes 56 of the 96 nightly minutes | MERGE-INTO the new engine's harness (ruling 15); h2/ retires only after the new engine's fuzz has an output bound whose plant fires | ROADMAP B679; armor row 6 |
| HG-25 Nightly runner and its 6 jobs | 477 (the runner and nightly_check) | long runs | plausible | severe | none recorded; it has run daily since 2026-11-11 (gh run list) | its macOS job found no runner on 12-01 and 12-07 | KEEP-BLOCK nightly; the receipt read at session open; the three h2 jobs move with HG-24 | ADR-393; ADR-209 item 4; tools/nightly/jobs.json |
| HG-26 Legacy-shell checks born from a heard or CRITICAL defect (+ mpe_check, waveshape_check, routing_check) | 5,839 (12 files) | each reproduces a heard or CRITICAL defect | normal | severe | YES, every one: B114, B116, B148, B149; the channel-0 wheel (f4492745); dead slots (a6560aa2); the width cliff (7743ed60); a feedback loop one host buffer late (0488d3a4) | one rule each | KEEP-BLOCK (the template for what earns a test) | tools/mpe_check.cpp:244; tools/routing_check.cpp:998-1014 |
| HG-27 Legacy-shell contract oracles (the other 8) | 2,924 | features pinned as built on a frozen shell; note lifecycle (conformance); saved corners (morphlayout) | normal | moderate | mostly none | 84 commits | KEEP-BLOCK until the legacy shell retires; on the deferred list | verify:1105 |
| HG-28 Legacy factory bank and preset oracles | 974 | the legacy bank (docs/presets/factory) loads, re-saves and sounds | normal | severe (load, re-save, non-finite legs) | B454 preset_pitch; bank reds were re-baselines | 5 re-baselines | KEEP-BLOCK; the exemplar legs to REPORT on the deferred list | tools/bank_check.cpp:13-22; verify:1101 |
| HG-29 Lab-page fidelity sweep | 1,755 | prototypes load and behave | normal | minor | trivial (a ReferenceError and similar) | the clearest flake record (B362, ADR-214, B692) | KEEP; REPORT on the deferred list | ADR-214 |
| HG-30 Generated-control reachability | 2,354 | every control can be reached (the 29 dead controls) | normal | moderate | YES: presentation_check's range mismatch | reds from stale generated files | KEEP-BLOCK | traces/2026-09-19-pad-assign-bend-wheel.md:88 |
| HG-31 Design chain, engine needs, splash art, engine words | 980 | ADR-346 numbering between sessions; the GUI charter's records; the human's banned words | normal | moderate (a duplicate ADR or B number) | bookkeeping drift | reds on out-of-scope rows | KEEP-BLOCK; changes to GUI-owned checks go through the GUI session (ADR-336) | tools/design_chain_check.py:355-397; docs/design/CLAUDE.md:39 |
| HG-32 GUI 3 seam and browser self-checks | 1,802 | the GUI's seam and its in-browser behaviour | normal | moderate | YES: MP3 Option-drag; a freeze that shipped twice | 56-311 s per fast | KEEP-BLOCK; skipped on records-only diffs that leave docs/design alone; any other path set is the GUI session's call | verify:705-722 |
| HG-33 Process ledgers and registries | 5,405 | gate integrity and process drift | normal | moderate (gate integrity) | no product defect | 72 strict-red mentions | KEEP-BLOCK, roadmap_check included (ADR-393 item 4, ADR-394). patch_check RETIRE-WITH-BLADES: it reads the blade bank's translation, and agent_manual_check's patch leg goes with it. manual_scaffold, agent_manual and playbook rule 1 on the deferred list | tools/patch_check.py header; ADR-308, ADR-413 |
| HG-34 Clean-room scaffolding in horde | 1,898 | blade-era data consistency | contrived | minor | none | n/a | RETIRE-WITH-BLADES; engine2_cleanroom_check's identifier deny-list (331) stays; the two reference-render tools went 2026-12-24 (B760) | inventory HG 34 |
| HG-35 FX-module hosting gates | 2,114 | admission, rack, overlay, state budget | plausible | severe (state budget) | YES: admission red on A11; rack_check red on its first run | dormant while FX hosting is paused | KEEP-BLOCK | ADR-421, ADR-423 |

**FX admission baseline** (HG-35's subject and the comparison model; not counted again):

| FX row | Guards | L | C | Caught real bugs? | Treatment |
| --- | --- | --- | --- | --- | --- |
| FA-1 Declarations and manifest honesty (A1, A12, A13) | a manifest matches the code | normal | moderate | YES: Mangle's manifest said 2,176 B, its code wrote 2,432 B | KEEP-BLOCK |
| FA-2 Determinism, block independence, reset (A2, A3, A15, A17) | severe class, exact | plausible | severe | before admission: Mangle L0011 | KEEP-BLOCK |
| FA-3 Latency truth (A4) | the causality leading edge | plausible | moderate | a definition question (Kiln, ADR-402) | KEEP-BLOCK |
| FA-4 Silence, tails, non-finite, live state (A5, A9, A20) | severe class | normal | severe | YES: Mangle L0003's DC pedestal | KEEP-BLOCK |
| FA-5 Real-time safety (A10) | severe class; the planted malloc runs first | normal | severe | none on four modules | KEEP-BLOCK |
| FA-6 Parameter classes and flip clicks (A11) | flip clicks | normal | severe | YES: Scape's Era switch at 58.4 dB | KEEP-BLOCK |
| FA-7 Gain, off and stereo image (A6, A7, A8) | level and image | plausible | moderate | partly: Mangle L0009 | KEEP-BLOCK |
| FA-8 Saved state: completeness, exactness, size (A17, A18, A19) | severe class | normal | severe | none; it forced the budget rulings | KEEP-BLOCK |
| FA-9 Rows for things not yet built (A21, slot rows) | specified only | n/a | moderate | none | KEEP, run once a subject exists (the model for "no gates ahead of the thing") |
| FA-10 The controls machinery (plants, NOT PROVEN, PINNED) | vacuity | normal | moderate | YES, in the harness (audit M5) | KEEP-BLOCK |

## 3. Clean room (cleanroom-tests a1beeb6, cleanroom-engine 9189fe2): deferred

Every treatment here waits for the human's ruling on the lead's clean-room recommendation (where the engine lives,
and who writes its tests). The ratings stand; the last column is what they imply once that is ruled. Changes go by
brief under ADR-247, carrying only the ruled treatments and no builder numbers (B519). Each move gets a row in
docs/port/cleanroom-rulings.md.

| Family | Size (lines, approx.) | Guards | L | C | Caught real bugs? | Cost | Treatment the rating implies | Evidence |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| CR-1 QS-4 on ordinary events (item 9 core cases, detector, calibration) | ~1.0k | clicks on ordinary events | normal | severe | YES: bb6b815, found by the sealed hold-out A5 | calibration took 5 rounds | KEEP-BLOCK | ADR-278, ADR-288 |
| CR-2 QS-4 on ideal-law tails (probe rule, Fold and Crush twins, stepped changes, key-off windows) | ~0.7k (+~0.9k report) | the detector on ideal laws | contrived | minor | none: every case fired on an ideal law | ~16 of 97 rulings rows; ten spec rounds | PINNED, then REPORT once a listening clip is heard clean (standard §4.4), 9.b1 included | ADR-248 ruling 1 |
| CR-3 BL-12 loop contraction and chaos map | ~2.2k (+~2k report); full grid 5-15 min | the blade loop | contrived (blades leaving) | minor | four faults in the blade loop | 7 human rulings; spec rounds 20-25 and 50 | RETIRE-WITH-BLADES | ADR-350, ADR-387 |
| CR-4 ED-7 short-taper reference | ~5.9k (3.8k of tables); R ~200 CPU-min to regenerate; 7.7 ~23 min | blade tapers | contrived | minor | none by 7.7 or 7.8 | the costliest gate per unit of audible value | RETIRE-WITH-BLADES | cleanroom-tests REPORT.md:1682, :2174 |
| CR-5 FM free and pitch FM | ~2.2k; 54 items | a blade mode | contrived | minor | two (800fa9f; the exp2 cache gap) | Q-TA-70 to 79 in four days | RETIRE-WITH-BLADES | ADR-360, ADR-387 |
| CR-6 Blade laws and non-loop blade anchors | ~1.8k | blades | contrived | moderate | none (test faults B-18 to B-20, B-27) | 279a081 | RETIRE-WITH-BLADES; the port anchor becomes the donor engine's blades-off plain-saw render (chart swarm[1]) | the 2026-12-08 poll |
| CR-7 DT-3 sample-rate independence | ~0.65k (+~1.1k report) | the same sound at every rate | normal | moderate | YES: three law defects | 3.b red on one blade preset | KEEP-BLOCK; 3.b's blade case goes with the blades | cleanroom-engine REPORT.md:145 |
| CR-8 Aliasing floors (QS-1, QS-2, ED-1a, QS-11, QS-3) | ~0.6k | audible aliasing | normal | moderate | none; every red was the floor or its reference moving | reference revised three times | KEEP-BLOCK at the anchors (ADR-278 already rules this) | ADR-278, ADR-298 |
| CR-9 Swarm laws and anchors | ~1.9k; 28 items | the swarm, which every oscillator is | normal | moderate | none (five test faults) | round 51 | KEEP-BLOCK; one test per law | ADR-352 |
| CR-10 Voice, envelope, allocator, transport, cost when off, source slot | ~1.9k | voice behaviour | normal | severe | YES: 16.1 (52f3c7e); bb6b815 | low | KEEP-BLOCK | 52f3c7e |
| CR-11 Sub and noise oscillator laws | ~3.9k; 50 items | the sources | normal | moderate | YES: six faults (bc84ae4) | item 25.4 needed two rounds | KEEP-BLOCK; item 25.4 to REPORT | ADR-298, ADR-299 |
| CR-12 Bank-wide oracles | ~2.2k; 42 items | the bank | normal | severe | YES: five defects (52f3c7e) | cheap per defect | a named hole: its subject goes with bank/; re-pointed at the Demo (wavetable) section at S8 | 52f3c7e |
| CR-13 State, host values, live and inert, reservations, GUI snapshot | ~2.9k; 53 items | saved state | normal | severe | YES: B-78 (oscN.on) | rounds 26-30's reserved rows | KEEP-BLOCK; item 30 (a sampler reservation, not in 1.0) to REPORT | rulings rows 31, 33-34, 45-49 |
| CR-14 Zipper and parameter smoothing | ~0.96k | zipper noise | normal | moderate | YES, indirectly: 14.2 passed vacuously until 52f3c7e | B-27, B-50, B-54 | KEEP-BLOCK | 52f3c7e |
| CR-15 Determinism, block-size independence, non-finite guards | ~0.66k; 10 items | severe class | normal | severe | none (green at first contact) | low | KEEP-BLOCK; check that it covers armor row 3 before S7 | 26025e8 |
| CR-16 Real-time safety (inspection, RTSan, TSan) | ~0.63k | severe class | normal | severe | YES: RT-1 (52f3c7e) | low | KEEP-BLOCK | 52f3c7e |
| CR-17a Morph resolver for 1.0 (item 34) | ~3.5k | morphing through the full depth of every parameter | normal | severe | YES: B-78 | B-71 to B-78 | KEEP-BLOCK | Q-TA-73 to 76 |
| CR-17b Structure blend, after 1.0 (item 35) | ~1.2k; 19 items | a feature outside 1.0 | n/a | n/a | none against an engine (five test faults) | about one week | dormant until the feature is built (standard §4.5) | ADR-377 |
| CR-18 WebAssembly parity and chaotic states | ~1.2k (+~0.8k report) | parity of the lab build | contrived | minor | none | B-47, B-48, B-56, B-67; two rulings | REPORT | ADR-287, ADR-364 |
| CR-19 CPU and memory (PF-1 to PF-11) | ~0.89k | CPU and memory | normal | severe | YES, through reports (PF-1) | PF-3's guard refused 16 attempts | KEEP-BLOCK; PF-1 joins B684's ruled instruction-count gate | ADR-358; ADR-398 item 2 |
| CR-20 QS-9 four-hour soak | 139 (+16 CPU-hours a run) | long-run drift | plausible | severe | n/a: never run | scheduling only | BLOCK at release (armor phase 3); a named hole until its first run | ADR-284, ADR-347; blind-spot-armor.md:179, :207 |
| CR-21 Engine-free evidence tools and reference tables | ~10.8k report lines (+3.8k csv) | evidence behind the rulings | n/a | n/a | decided 61 of 97 rulings rows | ~200 CPU-min to regenerate R | the blade reports retire; the rest archived as evidence, no upkeep | docs/port/cleanroom-rulings.md |
| CR-22 Must-fail controls (cross-cutting) | 283 of 437 items | vacuity | n/a | n/a | found 14.2's vacuous pass | 41 of 80 builder findings are test questions | not counted: one plant and one control per gate stay; grids are cut | standard §3.6 |
| CR-23 Upcoming items 36-39 (~49 sub-checks) | not written | modulation, LFOs, ORBITAL, loops | n/a | n/a | n/a | the next large test spend | not authored until the ruling; then each sub-check classified first | SPEC-ENGINE §10.1 |
| HO-1 Sealed hold-out (horde B517, 29 checks) | sealed | the engine against checks no builder has seen | normal | severe | YES: A5 found bb6b815 | a fresh session per reseal | KEEP; blade items retire; about 11 rewritten and resealed by a fresh session outside every builder repo; about 7 have nothing left to check | ROADMAP B517; MEMO-architecture §6 |

**Chart acceptance lines this touches** (chart-out/chart.json; standard §4.6). The other lines are rated before
the next box fill.

| Chart line | Under the standard |
| --- | --- |
| shell[5], state[1]: every earlier chunk or IF-4 version migrates, with goldens | migrations from the first release's IF-4 version on |
| swarm[1]: bit-identical to the donor engine with blades off | a port anchor (standard §3.3 (c)), retired when the port is done |
| glide[0]: glide_check against bend-lab's goldens | stays: they carry the glide laws the human approved by ear (B504) |
| sources[0] (item25_sub_dc, item30_sampler_reservation); voices[0] (item09_clicks) | stand until the clean-room ruling; reworded "measured" in the PR that rules CR-11's 25.4, CR-13's item 30 or CR-2 |
| mixer[0]: item04_loudness_oracle (OU-2, on the bank) | a named hole until the Demo (wavetable) section at S8 |
| mixer[3]: the latch | the 1.0 engine's output guard (armor row 3) |
| oscillator[2], wavetable[1]: timed runs | checkpoint and release acceptance in the human's window (CONTRACT §6.1), not per change |

## 4. Totals and estimated savings

**Rows per treatment** (counted from the tables above; a split family is counted under its main treatment):

| Treatment | Wavetable | horde | Clean room (implied, deferred) |
| --- | --- | --- | --- |
| KEEP-BLOCK, no change | 18 (X1 moves the proofs and `.D.` entries in most) | 25 (6 with a proposal on the deferred list) | 12, plus HO-1 |
| KEEP-BLOCK, part skipped on records-only diffs | 0 | 4 (HG-3, 6, 8, 32) | 0 |
| KEEP-BLOCK nightly, h2 jobs re-pointed | 0 | 1 (HG-25) | 0 |
| KEEP-BLOCK, part RETIRE-WITH-BLADES | 0 | 1 (HG-33: patch_check) | 0 |
| NARROW | 1 (WT-13) | 0 | 0 |
| DEMOTE-TO-REPORT (or PINNED, then REPORT) | 2 (WT-12, WT-14) | 0 now | 3 (CR-2, CR-17b dormant, CR-18) |
| RETIRE | 2 (WT-4b; WT-15 at the frame-count ruling) | 0 | 0 |
| RETIRE-WITH-BLADES | 0 | 2 (HG-23, HG-34) | 4 (CR-3 to CR-6) |
| MERGE-INTO (re-point) | 0 | 1 (HG-24) | 0 |
| Decided by C1 | 1 (WT-S) | 0 | 0 |
| Named hole | 0 | 0 | 2 (CR-12 until S8; CR-20 until its first run) |
| Support, process, no proposal, not counted | 3 (SHARED, OUT, WT-19) | 1 (HG-21) | 3 (CR-21 to CR-23) |
| **Rows** | **27** | **35** | **25** |

**Checks and lines per treatment** (std/rev_totals.py):

| Treatment | Wavetable: entries; recorded s; lines | horde: tool files; lines | Clean room: lines (approx.), deferred |
| --- | --- | --- | --- |
| KEEP-BLOCK | 347; 2,199.9 s; 25,636 (1,929 of them shared support) | 141; 57,328 (+6 files, 3,490 lines skipped on records-only diffs) | ~19.5k, plus HO-1 |
| NARROW | 22; 14.6 s; 713 | 0 | 0 |
| DEMOTE-TO-REPORT | 20; 17.7 s; 2,662 | 0 now; the deferred list touches 23 files (10,002 lines) | ~3.1k |
| RETIRE | 6; 47.9 s; 582 (+~170 in WT-4a's files) | 0 | 0 |
| RETIRE-WITH-BLADES | 0 | 21; 10,478 (+3 nightly job rows) | ~12.1k, plus the blade share of ~10.8k report lines |
| MERGE-INTO | 0 | 13; 5,774 (re-pointed, not deleted) | 0 |
| C1 (spacing variants) | 55; 87.1 s; in other rows' files | n/a | n/a |
| Named holes | n/a | n/a | ~2.3k (CR-12, CR-20) |
| Not a gate | 2,008 lines (clips, baker) | n/a | n/a |
| **Total** | **450; 2,367.1 s; 31,601** | **181; 77,070** | **~43k in all (rows overlap; some files uncounted)** |

**Estimated savings.** Projections add recorded per-entry seconds; nothing was re-run.
- **Wavetable, per change.** 2,367.1 s of serial ctest today. With X1 and the rulings in batch C: **281.0 s, 88%
  less, about 35 minutes saved on every `./verify`**. X1 gives 2,042.5 s of the saving; the demotions and
  retirements give 43.6 s (WT-15 27.7, WT-14 11.8, WT-4b 3.0, WT-12 1.1).
- **When S4's builder starts**, its 40 NOT-YET hooks start running. Priced at their proof twins' recorded times
  (524.9 s), less the two over 30 s that the standing delegation moves to close (s4.wtf7.u9 196.6 s,
  s4.wtf7.M.plain_rms 193.9 s): **about 415 s per change**, serial. The -j4 run would lower both figures; by how
  much is unmeasured.
- **Stage close** runs everything but the retired rows: 2,319 s (38.7 minutes) serial before C1, about 47 minutes
  with S4's hooks, plus the build (unmeasured). That is over the 30-minute target. The levers are -j4 and the C1
  ruling (WT-S, 87.1 s); the second time budget will show where it lands.
- **horde, records-only commits.** 117 of the 223 non-merge commits since 2026-11-23 touched only records. Their
  fast took 139 s to 336 s, mostly the five background gates. Under the records-only rule they run the foreground
  only: projected about 30 to 60 s, unmeasured.
- **Lines that stop needing upkeep:** horde 21 files (10,478 lines) retire with the blades and 13 (5,774) are
  re-pointed; the wavetable retires 582 lines (+~170) and prints 2,662 more without a duty to fix them to green.
  The clean room's ~12.1k blade test lines, its R regeneration (~200 CPU-min), the 7.7 long run (~23 min) and
  10.b6's full grid (5-15 min) go with the blades, if the clean room continues.
- **The human's attention.** PINNED, the effort cap and "a NOTE or NONE never becomes a P-reading" replace
  one-at-a-time polls (the clean room's eleven "reported, not judged" rulings, ADR-421's rulings 20-25) with one
  batched list per checkpoint.

**Top 10 past edge-case episodes, and what the standard would have done**, ranked by recorded cost:

| # | Episode (inventory) | Recorded cost | Cell | What the standard would have done |
| --- | --- | --- | --- | --- |
| 1 | EC-6 B714 FX hosting, stages 1-2 | 118 commits in 13 days; ADRs 410-417; 22 traces; S2 reached round 13 | contrived x severe (the races: no recorded occurrence); normal x severe (the missing flush-to-zero) | The races get the generic guard, the per-format round trip, not a leg each. BLOCK with one plant for the flush-to-zero guard. Keep the review that caught two dropped checks (a weakening). Stop once the severe items are green: no round 13. |
| 2 | EC-5 Blind-Spot Armor (B448) | 66 commits; 51 PRs; 26 traces; the fuzz built three times | severe rows BLOCK | One plant per severe row. The soak is a release BLOCK and the fuzz a nightly BLOCK, not per change (9 of 9 and 0 of 20,000 runs clean). Effort first to what the audits found. No critic passes on the fuzz tooling (ADR-215 item 5). |
| 3 | EC-1 Blade edge law and DT-3 3.b | ~16 of 54 spec rounds; 23 of 79 builder questions | contrived x minor | NOTE, or REPORT at the anchors, and listen first. No listening finding came from this work. |
| 4 | EC-2 QS-4 disputes | 12 ADRs in 16 days; 11 say "reported, not judged" | contrived x minor (ideal laws); normal x severe (real flips) | PINNED plus a listening clip turns eleven polls into one rule. BLOCK stays on the real catches: ADR-239's linear fades and ADR-218's flips with no crossfade. |
| 5 | EC-3 BL-12 at full amounts | 4 spec rounds in 2 days; 7 rulings; reversed 13 days later by an ear test | contrived x moderate (outside the shipped region) | NOTE, then listen first: the ear test comes before any spec round. |
| 6 | EC-9 Wavetable S3 preparation | 66 of 186 commits on one day; 8 gate fix rounds | plausible x minor (the gates' own blind spots) | One review round for test tooling. A blind spot becomes a gate only when it names a player-reachable input in a BLOCK cell, as ruling 26 did for bright-saw glides. |
| 7 | EC-10 Wavetable S6b preparation | 8 review rounds; 13 commits; P-52 (2) | plausible x moderate (a builder breaking its charter) | Keep the cheap lane-isolation checks. One review round, not eight. |
| 8 | EC-11 Independent check, similarity gate, hidden sources | rulings 18-25; P-67 to P-73; S2 waited 3 days, "check owed" | normal x moderate (F-1, F-2); plausible x moderate (copying) | The independent check, once per checkpoint and started when the brief issues, so no close waits on it. The similarity gate prints at close; the hidden sources get a NOTE. |
| 9 | EC-12 Residual click check | 7 tests; A4 tightened Spectral log so that no conforming build fails | normal x severe (clicks on rich-saw glides) | The same as ruled: a gate from S4, which the human chose over "Keep it a report" (ruling 26). A4 was the right repair of a gate defect (standard §4.4). The cost to cut is the preparation rounds, not the gate. |
| 10 | EC-4 FM free's modulator start, BL-19, the 8 Hz trial | 4 spec rounds in 2 days; 4 ADRs | contrived x minor | NOTE ONLY. ADR-360 left the engine unchanged, and FM free left with the blades 4 days later. |

**Counter-examples the standard keeps** (their cost was earned): EC-7, ADR-418's save and host-load holes
(normal x severe: BLOCK, the uninitialised AU legs included; what to cut is the spec process, since round 68's first
draft "grew rules nobody ruled"); EC-16, state-size budgets (plausible x severe: hosts lose large chunks silently;
cut the re-derivation rounds, not the cap); EC-12 (row 9). The rest, one line each: EC-8, WebAssembly knife edges:
NONE. EC-13, the counter under load: NOTE (the instruction count gates; the timed run is checkpoint acceptance).
EC-14, the sluice-hold gate: on the deferred list. EC-15, tolerance-registry governance: a new tolerance registers
without a poll; loosening stays the human's.

**Lead follow-ups (no ruling needed):** re-triage P-76 to P-96 under standard §4.3 before checkpoint 2; rate the
chart's acceptance lines before the next box fill; tell the GUI session about the records-only rule (ADR-336).

## Rulings (all 17 accepted by the human, 2026-12-08, ADR-426)

Four batches, all accepted. Recorded as ADR-426 (rulings 1 to 17 as its items A1 to D17; ruling 14 as ADR-424); each
one's ROADMAP row lands on its work PR, the wavetable's also in STAGES.md.

**A. The standard (one ADR)**
1. Adopt TEST-STANDARD as one ADR, with this list as its appendix rather than a living document? It amends ADR-089
   (a new check enters only as BLOCK or REPORT), ADR-180 §1 and the charter's Gate wiring text (a REPORT check is
   wired with a `REPORT: <cadence>` header that test_table_check accepts), ADR-197 (a new tolerance needs no ADR,
   loosening stays yours, and ruled cadence skips count as expected skips), and, for the wavetable, CONTRACT §6.2
   (a demotion argued from the risk class needs your ruling plus engine-free risk evidence, never the builder's
   numbers). **Recommended: yes. ACCEPTED 2026-12-08.**
2. When a gate fires on an engine-free conforming reference, may the lead pin it (it prints PINNED, never green,
   never blocking) and put it in the next checkpoint's batch instead of halting the stage? Anything you could hear
   goes into your listening batch as a clip first. **Recommended: yes. ACCEPTED 2026-12-08.**
3. Keep numeric margins in the TEST-PLAN only, so the spec states the requirement and changing a margin edits one
   file and re-takes no spec? Forward only. **Recommended: yes. ACCEPTED 2026-12-08.**
4. Run the independent spec-only check once per checkpoint (four remain), starting when the checkpoint's first
   brief issues, with only its BLOCK-cell findings holding a close? **Recommended: yes. ACCEPTED 2026-12-08.**

**B. Cadence (these are skips under ADR-089: every gate keeps its verdict at close, but a failure is found later)**
5. Wavetable: per change, skip the 231 `proof`-labelled and `.D.` entries (2,042.5 of 2,367.1 recorded seconds) and
   run everything when a change touches tests/, tools/ or harness/, at every close and at every checkpoint, with
   ctest at -j4 under nice and the 37 CPU entries serial? Risk: a plant that stops firing, or an engine change that
   hides QS-4's planted steps, is found at close, within the same stage. Per-change ctest goes from 2,367 s to
   about 325 s (281 s with batch C). **Recommended: yes. ACCEPTED 2026-12-08.**
6. A standing delegation: the lead may move to close, with a TRIAGE line, any entry recorded over 30 s per change
   whose render cannot be shortened, and the slowest entries whenever the per-change median stays over 120 s
   through two closes. Nothing leaves close; the risk is ruling 5's. Its first use would be S4's two loudness hooks
   (about 390 s). **Recommended: yes. ACCEPTED 2026-12-08.**
7. horde: when a diff touches only DECISIONS.md, ROADMAP.md, traces/, integrations/, specs/*.md, or docs/ outside
   docs/design, docs/reports and docs/scalpel, may fast skip its five background gates (gui3_seam, gui3_browser,
   sandbox, build_flags, stop_gate)? Every foreground gate still runs, golden_pin_check included. This amends the
   charter's `fast` definition. 117 of 223 commits since 2026-11-23 were records-only.
    **Recommended: yes. ACCEPTED 2026-12-08.**

**C. Wavetable demotions (each amends the ruling named)**
8. Retire the WT-43 hash tier: the bit-for-bit hash comparison inside the WT-43 entries (~170 lines) and its 3
   ulp_nudge plant entries (WT-4b)? The coefficient tier (within 1e-6 of peak, any machine) stays. 1 ULP is
   inaudible, and the tier's one catch (8aa53c2) was inaudible. Amends ADR-405 rulings 5-6 and SPEC-WAVETABLE
   WT-43. **Recommended: yes. ACCEPTED 2026-12-08.**
9. Until the first public release, when a core fix moves a golden past the coefficient tier, re-freeze it in place
   with a TRIAGE line, and start versioning at the first release? Amends WT-43's "old versions stay buildable" for
   unreleased versions. **Recommended: yes. ACCEPTED 2026-12-08.**
10. Narrow tier-1 (WT-13, 22 entries): block above -90 dB below peak (20 dB inside ruling 27's -70 dB click limit),
    print from -120 dB, and drop ruling 20's literal bit-for-bit stop? CONTRACT §5.4's tier 1 moves with it.
    Amends rulings 20 and 25. **Recommended: yes. ACCEPTED 2026-12-08.**
11. Move 20 entries to report-only at close: WT-12's read counters (18) and WT-14's similarity gate (2)? WT-3a's
    instruction count already judges any read that costs CPU, and the independent check guards against shared
    misreadings whatever their cause. Amends rulings 15, 19 and 21-24; WT-F24 is reworded "measured".
    **Recommended: yes. ACCEPTED 2026-12-08.**
12. Retire WT-15's frame-literal scan (3 entries) when you rule the frame count (ADR-415 ruling 1), running it at
    close only until then? **Recommended: yes. ACCEPTED 2026-12-08.**
13. Rule C1, the level spacing, by ear before S4 starts? Of WT-S's 55 spacing-variant entries, the chosen
    spacing's then take their parent family's treatment and the rest retire. **Recommended: yes, from S3's glide
    clips. ACCEPTED 2026-12-08.**
    Not asked, kept as you ruled: WT-9's residual click gate from S4 (ruling 26), WT-6's direct-sum FFT check
    (ruling 23), WT-11's 1e-3 one-gain bound (ruling 18).

**D. Later or conditional**
14. Record the 2026-12-08 poll (blade code leaves before S7; the yardstick is not the old bank) as an ADR amending
    ADR-422's "after the factory patch session"? Until then the lead acts on neither text.
    **Recommended: yes. ACCEPTED 2026-12-08. Recorded as ADR-424.**
15. When the blade code goes: retire HG-23 (after armor rows R1, R3, R5, R6, R10, R11 and S5 are re-pointed), HG-34
    except engine2_cleanroom_check's deny-list, and patch_check with agent_manual_check's patch leg; re-point
    HG-24's checks and the three h2 nightly jobs to the new engine, retiring h2/ only after the new engine's fuzz
    has an output bound whose plant fires; and approve, as one, the new baselines of weakening, golden_registry,
    tolerance_registry and parity_floor and the armor catalogue's re-pointing?
    **Recommended: yes. ACCEPTED 2026-12-08.**
16. Defer every horde legacy-shell cleanup (HG-2; HG-4's control grids; HG-11's history sweep; HG-27; HG-28's
    exemplar legs; HG-29; HG-33's manual_scaffold, agent_manual and playbook rule 1) to one ruling when the legacy
    shell retires? None touches S4 to S8. **Recommended: yes. ACCEPTED 2026-12-08.**
17. Defer every clean-room test change (the ADR-247 amendment, the CR demotions, items 36-39, PF-1's
    instruction-count gate) until you rule on the lead's clean-room recommendation?
    **Recommended: yes. ACCEPTED 2026-12-08.**

**Additions the lead makes under ADR-089** (no ruling needed; listed so you can see them): the wavetable's ASan and
UBSan build at every close, with a planted out-of-bounds read; `codesign --verify --deep` on every install; the
nightly receipt read at session open, a night with no runner counting as a hole; the 1.0 engine's output latch as
an S7 acceptance line; and, before any public build, the new engine's parameter-id lock, state corpus and
malformed-chunk refusal.
