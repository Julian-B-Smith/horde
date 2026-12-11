# MODULARITY: what a new part must declare on ingest

**Status: ADOPTED 2026-12-08 (ADR-429). Last verified 2026-12-10.** Sections 1 and 2 are enforced. Sections 3 to 5
state their rules; each is a visible HOLE until the check named under it lands (B743 to B745).

**Origin: horde lead session, 2026-12-08, the human's request.** "Part of the modularity contract must be that
every new parameter plays well with the mod matrix and the morph, and that should be enforced automatically and
deterministically upon ingest." The human then ruled, by poll, that the same rule binds modulation sources, FX
module parameters, chart components, and presets and saved state (ADR-429).

## The rule

A part enters horde by declaring itself in one table or manifest. A deterministic check reads that declaration on
every `./verify fast`. A part the check cannot classify fails the check; it never passes by default. So nothing
joins the morph, the mod matrix, the host's parameter list, a patch or the chart without saying how it takes part.

This file states each rule once, then names the check and the must-fail plant that enforce it. The rules come from
the specs, which this file cites and does not restate. When a rule here and its clause disagree, the clause wins
and this file is the bug.

Every check below follows TEST-STANDARD (ADR-426):
- each rule has a must-fail plant that runs every time;
- a check that did not run prints as a HOLE, never as a pass;
- a REPORT leg prints its count and never sets the exit code.

## 1. Engine parameters: ENFORCED

**What a parameter declares.** A row of SPEC-ENGINE section 5 has these columns:
- **key:** the host and morph address;
- **law:** how v from 0 to 1 maps to the value (IF-11);
- **class:** M Morphable, S Structural or D Device, which is the morph's input (IF-4);
- **rate:** C, A, N or T;
- **PV:** whether a per-voice route may reach it (MS-12).

Rate and PV together decide what the matrix can do with the row.

**The check.** `tools/param_contract_check.py`, wired in `./verify fast`, BLOCK. It has one tag per rule. Its
header lists every rule with the clause it rests on, and the plant that must turn it red:

| Tag | Rule | Rests on |
|---|---|---|
| `structure` | Every table line under section 5 is a row the reader reached, so a new `### 5.9` table, a row after a blank line, or an indented table cannot skip the rules. | (completeness) |
| `rate` | The rate cell is C, A, N or T. | 5.1 Rate |
| `pv-cell` | The PV cell is `yes` or `—`. A typo would drop a destination silently. | 5.1 PV |
| `class` | The class cell is M, S or D, with only section 5's qualifiers. | 5.1 Class, IF-4 |
| `step-rate` | A rate-T row is stepped. A stepped row is never rate C or A. | 5.1, PA-1, PA-2, PA-4, PA-5, MS-12 |
| `step-pv` | A stepped row takes no per-voice modulation. | 5.1 PV, MS-12 |
| `pv` | A continuous row has PV yes exactly when it is not reserved. | 5.1 PV, MS-12 (a), IF-3 |
| `structural` | A Structural row is stepped and rate T. | 5.1 Class S, PA-5, MO-5, MO-13 |
| `law-range` | A dB row starts at −∞. A `log, off zone` row ends above its off zone. | 5.1 law table, IF-11, SN-4 |
| `host-range` | A stepped host row has two or more options. A continuous one has a finite range with distinct ends. | IF-11, 5.1 |
| `reserved` | A reserved row's one value is at v = 0, and the reserved rows are exactly 5.8's. | 5.1, 5.8, PA-7, MO-13, RC-9.4 |
| `keys` | No engine key equals a morph or modulator key in the same host table. | IF-11, D.2, MS-40 |
| `sources` | MO-26's source list agrees everywhere it is listed. | MO-26, 5.2 to 5.6 |
| `rate-a` | The rate-A rows are exactly PA-4's audio-rate destinations. | 5.1 Rate A, PA-4, MS-41 |
| `pa4-reading` | PA-4's prose still reads as the check expects. | PA-4 |
| `pa8-names` | Every name in PA-8's live-when table resolves to a key or a named non-row. | PA-8, 10.1 item 11 |

**REPORT legs** (printed, never in the exit code; the clean room is the test author's, ADR-247):
- `transcription`: the clean room's hand transcription (`spec_manifest.h`) against its own spec copy;
- `delivery`: horde's section 5 against that copy.

An absent clean-room clone prints as a HOLE.

**Not gated yet; printed as NOTE every run.** No clause states these rules, so the human rules them first:
- whether a stepped row may be Morphable;
- whether a continuous row may be Device-class;
- whether a stepped row may have rate N;
- ids and id order (the id lock is a stub);
- RC-9.2's neutral default for a new row;
- PA-5's exception list;
- PA-8's completeness;
- an engine key's per-voice scope.

**Known future trips, by design.** The wavetable round's new classes (`retired`, spectral blend) turn `class` red
until their rules are written here and in the check. A third oscillator and any growth of PA-4 trip `sources` and
`pa4-reading`.

## 2. Modulation sources and modulator settings: ENFORCED

**What a source declares.** A row of MS-8's table (SPEC-ENGINE E.1). MS-8 "lists every routable source in 1.0", so
membership in it is what makes a source routable. Its columns:
- **source id:** the name a route keeps (MS-13, MS-16; routes are saved, MS-36);
- **scope:** `global` or `per-note`, or set by a modulator's key (`lfoN.voice`). The page reads it (MS-46, MS-47).
  "Per voice" is MS-12's word for a destination's scope, not a source's;
- **s:** its value in [0, 1] (MS-35);
- **new route starts:** `unipolar` or `bipolar`, the polarity a new route from it starts with (MS-13).

No clause gives a source a rate. Whether it is per-note and engine-local decides the path, together with PA-4: the
engine path or the outside path (MS-41).

**What a modulator setting declares.** A row of E.5 to E.8's key tables: its key, its range and its class, M or S,
optionally marked host. The settings join the morph (MS-27), the matrix (M rows, MS-12 (b)) and the host table
(E.5's host rows and MS-40's list), so section 2 covers them as well as the sources.

**The check.** `tools/modsource_contract_check.py`, wired in `./verify fast`, BLOCK. It has one tag per rule. Its
header lists every rule with the clause it rests on, the lead's readings, and the plant that must turn each red:

| Tag | Rule | Rests on |
|---|---|---|
| `src-structure` | Every table line under E.1 is an MS-8 row or a clause-table line. Each row has id, scope, s and new-route cells. No other `source id` table exists, except PM-8's (after 1.0). | MS-8, PM-8 |
| `src-ids` | Every id cell expands through a closed expander, and the ids are unique. | MS-13, MS-16, MS-36 |
| `src-scope` | The scope is `per-note`, `global`, or set by a key whose options are Global and Per note. | MS-8, MS-46, MS-47, LF-2 |
| `src-polarity` | The new-route cell is `unipolar` or `bipolar`. | MS-13, MS-8 |
| `src-path` | MS-41's engine-local sources resolve in MS-8 with the scope the engine path needs. | MS-41, MS-3, MS-4 |
| `src-lists` | LF-1, MK-5, MB-9 (bodies and count) and MR-1 agree with MS-8. | LF-1, MK-5, MB-9, MR-1 |
| `src-default-route` | MS-11's default route names MS-8 ids and real keys. | MS-11, X21 |
| `dest-morph` | No source moves the morph position: MS-12's and MS-29's text still says so, and no modulator key is a morph key. | ADR-425 R2, MS-12, MS-27, MS-29, IF-11 |
| `dest-scope` | Every modulator's settings table has a destination scope in MS-12. | MS-12, MS-46, MS-47 |
| `mod-structure` | E.5 to E.8 each hold one key table, every line is read, and the keys are unique. | MS-27, MS-12 (b) |
| `mod-class` | The class is M or S, optionally host. | MS-27, MS-40 |
| `mod-continuity` | An M row's range is a numeric span. | MS-12 (b) |
| `mod-host` | MS-40's keys exist; E.5's host rows collide with no engine key; E.6 to E.8 mark host only what MS-40 names. | MS-40, IF-11 |

**REPORT legs** (printed, never in the exit code):
- `src-delivery`: horde's MS-8 and E.5 to E.8 against the clean room's spec copy. An absent clone prints as a HOLE.
- `lab-morph`: the wavetable lab's routes to the morph position, against ADR-425 R2. It reads 0 when B737 lands.
  B737's own refusal plant is that row's gate.

**Not gated; printed as NOTE every run.** Two questions are the human's and are not decided here:
- how the macros, X and Y are named as route sources (MS-10 makes them sources; MS-8 has no row for them);
- the key names of ORBITAL's per-body settings, and whether home and initial velocity are keys or preset data
  (E.7, MB-10). E.7's per-body row is a named exclusion until then.

No clause states these as a rule, so they are printed and not gated: MS-6's maxima against MS-8's counts;
continuous implies M; rest values; per-source cost (MS-39); the modulators' host ids; the GUI's Mod lab sources;
per-source availability on the FX device (MS-38).

Spec defects the check can see print as FINDING lines. They never set the exit code.

**FX device (ADR-254).** The FX device hosts the same matrix and modulators (MS-38), so its sources are MS-8's
rows and the check covers them as built.

**Known future trips, by design.** When E.10 (the path modulator, after 1.0) is built, its `pathN.voice` scope, its
class `patch` and PM-8's table turn the check red until they are read here.

**Other coverage.** `tools/mod_check.cpp` (`./verify full`) is the legacy shell's ModCore oracle, and
`tools/measure_modsources.cpp` is unwired timing. Neither reads MS-8.

## 3. FX module parameters: HOLE (B743)

**Rule.** At admission, every module key declares:
- its law;
- its `mod` flag, where "no" is an explicit claim;
- its class;
- a name that holds no `/` and is unique among the module's keys.

These are RS-2.2 and RS-2.9. An undeclared field is refused and never defaults. Admission is the ingest point.

**Check:** partial. `tools/admission_check.py` and `tools/module_neutral_check.py` exist. B743 maps each RS-2.9
field to a refusal and its plant.
- FX work is paused (ADR-421), so the check is built now and gates FX when FX resumes.
- The field names wait on FOUNDATIONS' answer to `hypersaw-brief-manifest-law-mod-names`.

## 4. Chart components: HOLE (B744)

**Rule.** Every box of the ratified structure chart (ADR-425; v1 has 20 boxes in seven layers) declares:
- its layer;
- its one contract;
- the components it uses.

A check confirms two things:
- every uses-edge points down a layer, and the graph stays acyclic;
- each box's contract names its clauses, and those clauses exist.

**Check:** not yet built. The chart exists today only as an Artifact. B744 commits its declaration to the repo and
writes the check.

## 5. Presets and saved state: HOLE (B745)

**Rule.** Every field a patch or the host state saves is declared with:
- its owner;
- its scope: patch, device or session;
- its behaviour on load (ADR-418: hosts save the working sound itself);
- its migration when a default changes (ADR-197: every default change carries a migration).

A field no declaration names is a failure.

**Check:** partial. `tools/patch_check.py`, `tools/state_budget_check.py` and the C++ state, statefix and
presetstore checks exist. B745 maps them to the declaration and fills the gaps.

## What FOUNDATIONS gets

horde is the build that models future ones, so this contract is offered to FOUNDATIONS as a template. A notice
went to FOUNDATIONS on 2026-12-08, and nothing is owed on it. A brief proposing what FOUNDATIONS adopts follows
once sections 2 to 5 are enforced (ADR-429).
