# horde 2 — plan of record

**Last verified: 2026-12-06**, every part, against ROADMAP.md and DECISIONS.md on main `c934dea4`:
rows through B730, ADRs through ADR-421 with its amendments A1 and A2, and the GUI session's
records through GUI-77 and GB43 where a part needs them (ADR-346). ROADMAP B387; the human:
"Please pull up an updated plan map as well." This refresh covers everything since 2026-11-05:
the wavetable member replacing blades for 1.0 with three oscillators (ADR-387) and its isolated,
staged build (ADR-385), refocused on 2026-11-30 into three lanes and four sign-off checkpoints
with FX paused (ADR-421, B728); the new `wavetable` part; ADR-395's supersession of the
pre-horde-2 rows; and the module contract round and generic slot (B713, B714). Every part was
re-read by one agent and checked by a second; the order of work was checked the same way.

The earlier verifications are in git history: 2026-11-05 (main `e303e92`, through B625 and
ADR-366), 2026-10-27 (main `934449a`, through B559 and
ADR-294), 2026-10-17 (main `3f338ce`, through B503 and
ADR-231, with its follow-up on main `a94e97e` through B511 and ADR-236), 2026-10-09 (main
`b2177c2`, through B451 and ADR-199), its partial refresh of 2026-10-11 (main `6dd5884`, through
B457 and ADR-212, ten parts), and 2026-10-01 (records PR #888, `ecbb205`).

This is the README-level orientation for horde 2: every part, the rows and ADRs that govern it,
its status, what it needs first, the order of work, and what 1.0 is. It is a MAP of the records,
not a second copy of them.

- **ROADMAP.md outranks this file.** Task state, acceptance criteria and rulings live in the rows
  cited here. Where this plan and ROADMAP disagree, ROADMAP wins, and the disagreement belongs in
  [Inconsistencies found](#inconsistencies-found) until the lead fixes one or the other.
- **The visual map** is [`docs/design/h2-plan-map.html`](design/h2-plan-map.html). Serve the repo
  with `python3 tools/serve_labs.py` and open it. Click a part to see its rows (read live from
  ROADMAP.md), its decisions, and what it unblocks. `?check=1` runs its self-check; check 4
  compares the map with the parts table below, and check 5 proves the critical path. (No gate in
  `./verify` runs these five checks; `lab_load_check` only loads the page. Run them served.)
- **The user manual** (`docs/manual/`, B451) cites the part ids below. `manual_scaffold_check`
  (in `./verify fast`) fails if a manual entry names an id this table does not hold, so a part id
  is renamed or retired only together with the manual.

## How to read a status

| Status | Means |
|---|---|
| built | Exists and passes its gates; nothing more is owed for 1.0 except integration elsewhere. |
| in progress | Work is dispatched, or a built artefact (usually a lab) is waiting on the human's decisions. |
| ruled | The human has ruled what it is; no build is dispatched. |
| planned | Roadmapped, not yet ruled in detail and not started. |
| post-1.0 | After the stability line, by the human's ruling. |
| parked | Archived or tabled by the human. |
| superseded | Replaced by another part before it was done, by the human's ruling. The id is kept because the manual cites it; the part has no prerequisites and nothing depends on it. |

The table's last column is the part's place in 1.0 under the roster ADR-190 froze on 2026-10-07:
**in**, **conditional** (ships only if it meets the module 1.0 bar, B439, by the module cutoff),
**open** (not ruled), **out** (after 1.0), **parked**, or **superseded** (its place is taken by
the part that replaced it).

No part of horde 2 is **built** yet in this sense. The shell does not exist, so nothing is
integrated. Everything that exists is a lab, a lifted or ported core, a sibling module, a tool, the
new engine's spec and clean room, or the playable preview around the current engine (B458).

## The human's summary (2026-09-30), and where each item lives

| The human said | Part | Status now | Governing |
|---|---|---|---|
| "Scalpel and Horde Legacy engines combined into the new primary engine for Horde." | `engine2` (was `engine`, `port`); its wavetable member is built as `wavetable` | `engine2` in progress, at the bank stage with stages 1–8 accepted. For 1.0 the wavetable member replaces blades and the plugin has three oscillators, so SCALPEL becomes history and the blade engine joins `archived`. `wavetable` in progress and the focus since 2026-11-30: S2 closed, S3 in preparation | B327, ADR-223, B494, ADR-284; ADR-387, B655; ADR-385, ADR-421, B728; ADR-406 |
| "Bend laws system ported over from H1 (particularly the inertial mass-spring; my own proprietary concept)." | `bend` | planned. The port of the laws (B397, OPEN) and the glide system with the spring and scale quantize (B504, QUEUED) are still to come. The test plug-in gets a stand-in only: fixed ±2 st bend and the bank's glide (B632, OPEN). The silent spring waits until after 1.0 (ADR-371) | B397, ADR-096, B504, ADR-232, B632, ADR-370; B57 and B278 SUPERSEDED (B678, ADR-395) |
| "… pitch quantization interface from H1 will be ported over and made more generally available to other FX and devices …" | `quant`, `arps`, `seqgen` | `quant` planned, built with the pitch system (B504); `arps` in progress in the sibling Arp; `seqgen` after 1.0 | B391, ADR-190 A5; B554, ADR-290 (quantize on every pitch route); B539, ADR-264 (Arp); B88 SUPERSEDED (B678, ADR-395) |
| "All relevant parameters will be made available to modulation." | `seams`, `modmatrix` | `seams` ruled; `modmatrix` in progress: ruled into spec round 62 (B637), not built. B275's manifest process is superseded: the new engine's side is its manifest (SPEC-ENGINE §5.1), and one parameter table generated from SPEC-ENGINE §5 for every feature is open (B586) | B586, ADR-319 item 4, ADR-330; B637, ADR-371, ADR-379; B275 SUPERSEDED (ADR-186, ADR-223; B678, ADR-395) |
| "Modulators labs + envelopes labs will deliver the mod page interface." | `modulators` | in progress. The labs are built; the human ruled the spec by poll on 2026-11-06 and it is drafted as spec round 62, not built. The builder takes it after the morph, and the wavetable's S7 comes before it (ADR-421) | B208, B226, B366, B370, B377, B637, ADR-370, ADR-371; GUI 3's Mod page: ADR-338, ADR-340, ADR-341 |
| "All relevant parameters will be made available to morph." | `seams`, `morph`, `fxmorph` | `seams` ruled, as above. Since 2026-11-25 every FX module setting is a corner value too (ADR-410) | B586, ADR-319 item 4; ADR-410 |
| "Morph page labs will deliver the morph." | `morph` | in progress. The morph goes to the builder ahead of the remaining CPU work and is being wired into the test plug-in (B636, IN PROGRESS). Round 61's questions are ruled; structural keys follow their quantum pick (B635, OPEN), except the wavetable's corner tables, which blend (ADR-377 A3) and the on switches share one pick (B643, OPEN). The morph-blend-demo lab closed 2026-11-05 (ADR-369) | B211, B269 (DONE, judged B677), B424 (OPEN, IN for 1.0), B631, B636, B635, B643; ADR-370, ADR-373, ADR-377, ADR-383 |
| "Eventual inclusion of Tonality …" | `tonality`, `microtuning`, `mts` | `tonality` and `microtuning` after 1.0, with seam room required now; `mts` ruled IN, not built | B390, B431 |
| "History tree page concept will be ported over from H1 and rigorously tested for edge cases …" | `history` | planned. History is not yet re-earned in horde 2 (B389, OPEN, high priority). The new engine reserves what history needs (RC-11), and its snapshot and restore are not wired yet | B389, ADR-229 A1, ADR-235 item 2 |
| "All FX modules will be designed and built. Their preset systems will be roped into the larger preset system." | `rack`, `maw`, `sluice`, `reverb`, `echo`, `bulwark`, `eq`, `fxfilter`, `drive`, `ott`, `kchorus`, `mangle`, `presets` | `rack` in progress, paused since 2026-11-30 behind the wavetable, with B714 S2's stages B and C at low priority (ADR-421 ruling 3, A1 ruling 9). Scape (`reverb`) is the first audible module, on one generic slot with Weir's filter in the test plug-in (B710, B714 S1). EQ, Drive and Mangle pass horde's admission check, not yet hosted (B605, B726). The other modules are in progress in their own repos. `ott` planned, conditional; `mangle` conditional: hosted by the module cutoff, 2026-12-11, or moved after 1.0 by the human's ruling; `kchorus` after 1.0 | B393, ADR-190 A7–A8, B450, B395, ADR-202 (module presets over horde's store); ECHO a sibling (ADR-249, B526); EQ and Drive to Kiln, the FX filter to Weir, the Kuramoto chorus out (ADR-313); Mangle (ADR-331, B592); one generic slot (ADR-410, B714); budgets (ADR-401); glass (ADR-409, B712); the cutoff (ADR-236) |
| "The morph behavior of FX signal chains will be determined from labs." | `fxmorph` | in progress, paused behind the wavetable (ADR-421). The fx-chain-morph-lab rounds 1–3 closed (ADR-369); the human ruled FX morph per corner (ADR-410) and answered B713's questions (ADR-411); spec round 67 is delivered. B265 stays open as research | B265, ADR-193, B394, ADR-410, ADR-411, B713, B714 |
| "Global presets will be designed to encompass all capabilities of the synth …" | `presets` | in progress on raw material and the library only; the presets lab comes later, after the functionality (B395, OPEN). Every global preset richer than one morph-less oscillator before 1.0 is a 1.0 gate (B641). The bank is re-voiced at the factory patch session after the synth is built. Lane 2 of the refocus builds the eight factory tables (S6b), then the wavetable library (S6) | B395, B641, ADR-382; ADR-387, ADR-406, B709; B728, ADR-421; B257 SUPERSEDED (B678, ADR-395) |

The lead's additions, agreed by the human, with their status now: the new Sub (`sub`, in progress:
built in the engine's stage 6 and accepted, ADR-268, done when the new engine replaces the current
one), filters (`filters`, in progress: the DSP is Weir's, ADR-307), the mixer/routing lab (`mix`, in
progress; B402 OPEN), GUI 3 and the screens (`gui3`, in progress: it plays the clean-room engine in
the test plug-in), the horde 2 shell (`shell`, ruled: the B398 skeleton is OPEN, and the test
plug-in, B624, runs ahead of it), the legacy freeze tag (`freeze`, built: v0.9-legacy, 2026-10-17),
performance (`perf`, in progress: the CPU question moved to the wavetable, ADR-387, ADR-390), the
Sluice dependency (`sluice`, in progress), the testing apparatus (`testing`, in progress), and the
B331 lab-sync order ([Order of work](#order-of-work)), whose start, the SCALPEL C++ port, is
superseded because the port is retired (ADR-223).

Added since by ruling (2026-10-02 to 2026-10-09): the noise oscillator (`noise`, in progress: built
in stage 6 and accepted, ADR-268), true stereo (`stereo`, planned: its lab not started), the master
strip and limiter (`master`, ruled), MTS-ESP (`mts`, ruled, not built), ECHO (`echo`), Bulwark
(`bulwark`), the three simple FX modules (`eq`, `fxfilter`, `drive`), all five in progress,
Blind-Spot Armor (`armor`, in progress: the nightly runs, B671), conformance and distribution
(`distrib`, planned) and the user manual (`manual`, in progress; that it is for 1.0 is the lead's
default, open to the human, B451).

Added since by ruling (2026-10-15): the new engine (`engine2`), rebuilt from a user-level spec in a
clean room (ADR-223, ADR-224, B494). It supersedes the composed engine (`engine`), the clean port
(`port`) and edge correction as its own part (`edges`, ruled by ADR-222 and carried into the new
spec's ED rows).

Added since by ruling (2026-10-20): the horde FX device (`fxdevice`), after 1.0, with every
decision from now on stating its consequence for it (ADR-254, B528). Its own build waits with the
FX work paused on 2026-11-30 (ADR-421).

Added since by ruling (2026-10-29 and 2026-10-30): a basic Random page (`random`, ADR-312, B578)
in 1.0, now in progress, and Mangle, a seven-mode crush module in its own sibling repo (`mangle`,
ADR-331, B592), aiming for 1.0.

Added since by ruling (2026-11-07 to 2026-11-30): the wavetable oscillator (`wavetable`). QUADRANT
was filed as a candidate (ADR-384, B647), the isolated staged build was set up (ADR-385), and the
wavetable member replaced blades for 1.0 with three oscillators (ADR-387, B655); the blade engine
joined the archived engines (`archived`, ADR-406). On 2026-11-30 the human made the wavetable the
focus: three lanes (the builder on S2 to S5b, a second builder on S6b then S6, the lead on each
next stage's gates) and four sign-off checkpoints, the last being S7 and S8, the plug-in in Live
(ADR-421, B728).

## The parts

"Needs first" lists completion prerequisites: a part cannot be done before them. In the map, an
edge that cites a row or ADR is solid, and an edge that is this plan's own inference is dashed.
The basis of every edge is in the map (hover an edge, or click a part).

**Changes in this refresh (2026-12-06).** Checked against main c934dea4. One part added:
`wavetable`, the wavetable oscillator's staged build, S0 to S8. The human ruled that the wavetable
member replaces blades for 1.0, with three oscillators (ADR-387, B655), so it is the swarm's only
waveform source in 1.0. It is in progress: S0, S1 and S2 are closed (B705, B728), S2's independent
check clears it once faults F-1 to F-4 are fixed (ADR-421 A1 ruling 16), and S3 is in preparation
(ADR-421 A2). Since 2026-11-30 it is the focus (ADR-421, B728): three lanes (the builder on S2 to
S5b, a second builder on S6b then S6, the lead on each next stage's gates) and four sign-off
checkpoints, the last being S7 and S8, the plug-in in Live. The blade engine (SCALPEL) joined
`archived` (ADR-387, ADR-406). Three statuses moved, each on its record: `modmorph` planned →
ruled, not yet built (the workshop closed 2026-11-06, B396, ADR-372; ADR-371, ADR-377 and ADR-379
rule the rest); `rack` planned → in progress (FX became audible with Scape after the engine in the
test plug-in, ADR-408, B710; the module contract round is under way, B713, and the generic slot's
first stages are built, B714), paused since 2026-11-30 while the wavetable is the focus (ADR-421
ruling 3), with B714 S2's stages B and C continuing at low priority (ADR-421 A1 ruling 9);
`presets` planned → in progress on raw material and the library only, that is the blade bake (B706,
B709) and lane 2's S6b and S6 (B728, ADR-421 rulings 1 and 5), while the presets lab itself stays
open (B395). No other status moved, and no part id is renamed or retired. Prerequisites added:
`engine2` needs `wavetable` (S7 and S8 wire the member into its seam: ADR-385, ADR-421 ruling 6);
`testing` needs `wavetable` (B705) and `gui3`; `presets` needs `engine2`, `wavetable` and `morph`;
`patch` needs `rack` (ADR-410) and `engine2` (ADR-418); `gui3` needs `engine2`, `morph`, `rack` and
`modulators`; `rack` needs `shell` (B702); `seams`, `fxmorph` and `manual` need `engine2`;
`modmatrix` needs `morph` and `quant`; `modulators` needs `bend`; `mpe` needs `modulators`; `arps`
needs `history` (B577); `fxdevice` needs `sluice` (ADR-400). Prerequisites removed: `morph` no
longer needs `seams`, nor `presets` `intent`, because their bases, B275 and B257, are among the 140
rows ADR-395 superseded (B678). Eleven candidate edges, none of them in the 2026-11-05 map, were
dropped to break cycles with edges the map keeps: `wavetable` on `engine2`, `modulators`,
`modmatrix` and `gui3`; `seams`, `mix`, `shell` and `filters` on `rack`; `rack` on `patch`; `morph`
on `modmatrix`; `bend` on `arps`. So `wavetable` shows no prerequisite, although S7 waits for the
SPEC-ENGINE round (ADR-421 ruling 6) and its modulation destinations are added once modulation
exists (ADR-421 ruling 2). Rows: 355 added across 46 parts, besides `wavetable`'s 20; the table
holds them. Rows dropped: B32, B57, B88, B152, B170, B193, B257–B260, B264, B272, B275, B278,
B288–B290 and B303, all superseded by ADR-395 (B678), from the parts that listed them (`patch`
still lists B258, `noise`, `filters` and `sub` B275, and `fxfilter` B288), and B547 from `gui3`,
superseded by B549 (ADR-272 A1). GUI-n rulings and GB-n rows are cited in prose only: the map reads
`ADR-n` and `Bn` alone, so a GUI-n in a part's ADR list would fail its check 1, and a GB-n would
show as missing; this refresh stripped such cites from 32 parts' lists again. The earlier
refreshes' changes are in their traces (`traces/2026-10-09-h2-plan-refresh.md`,
`traces/2026-10-17-h2-plan-refresh.md` and `-r2.md`, `traces/2026-10-27-h2-plan-refresh.md`,
`traces/2026-11-05-h2-plan-refresh.md`).

<!-- parts-table:start -->
| Part | id | Status | Governing rows | Needs first | 1.0 |
|---|---|---|---|---|---|
| The new engine (clean room) | `engine2` | in progress | B494, B493, B497, B498, B500, B502, B514, B516, B517, B518, B519, B520, B521, B522, B523, B524, B525, B533, B534, B535, B551, B552, B568, B585, B586, B587, B588, B602, B606, B608, B609, B611, B613, B614, B615, B616, B618, B621, B622, B623, B624, B625, B627, B628, B632, B635, B636, B640, B643, B655, B658, B660, B667, B668, B670, B675, B687, B706, B709, B713, B729 | `audit`, `wavetable` | in |
| Wavetable oscillator (the wavetable build) | `wavetable` | in progress | B647, B648, B649, B650, B653, B654, B655, B656, B657, B658, B659, B661, B662, B665, B666, B667, B705, B709, B728, B729 | — | in |
| Composed engine (superseded) | `engine` | superseded | B327, B298, B252, B335, B310, B382, B355, B458, B655 | — | superseded |
| Engine audit + legacy roundup | `audit` | ruled | B376, B377, B386, B416, B420, B312, B378 | — | in |
| Edge correction (superseded) | `edges` | superseded | B383, B380, B378, B491, B466, B468, B470, B474 | — | superseded |
| Clean C++ port (superseded) | `port` | superseded | B385, B405, B404, B406, B379, B332, B378 | — | superseded |
| Seam contracts + readiness gate | `seams` | ruled | B276, B277, B280, B281, B282, B283, B285, B286, B339, B233, B586, B587, B588, B716 | `audit`, `engine2` | in |
| Bend laws + glide | `bend` | planned | B397, B504, B599, B632 | `engine2`, `seams` | in |
| Shared pitch quantizer | `quant` | planned | B391, B554, B504 | `bend` | in |
| MPE, aftertouch + MIDI basics | `mpe` | planned | B388, B431, B429, B449, B633 | `bend`, `modmatrix`, `engine2`, `modulators` | in |
| Modulators + envelopes | `modulators` | in progress | B208, B226, B366, B370, B377, B253, B267, B126, B540, B541, B542, B556, B590, B594, B601, B630, B633, B637, B704, B708 | `engine2`, `bend` | in |
| Mod matrix | `modmatrix` | in progress | B392, B207, B72, B270, B282, B532, B554, B630, B633, B637, B656 | `modulators`, `seams`, `audit`, `morph`, `quant` | in |
| Modulator morph | `modmorph` | ruled | B396, B601, B637 | `modmatrix`, `morph` | in |
| Morph: editor, laws, quantum | `morph` | in progress | B133, B211, B235, B268, B269, B424, B240, B308, B557, B585, B28, B555, B616, B631, B635, B636, B643, B704 | `engine2` | in |
| Macros + intent bus | `intent` | ruled | B443, B442, B270, B354, B453, B527 | `morph`, `modmatrix` | in |
| The new Sub | `sub` | in progress | B399, B327, B282, B514, B643 | `seams`, `engine2` | in |
| Filters | `filters` | in progress | B274, B287, B292, B566, B567, B574, B575, B580, B626, B659, B660, B714, B716 | `seams`, `engine2` | in |
| Mixer + routing | `mix` | in progress | B402, B225, B435, B23, B263, B499, B503, B549, B584, B616, B643, B714, B715, B716 | `sub`, `noise`, `filters` | in |
| True stereo | `stereo` | planned | B408, B414 | `engine2`, `filters` | in |
| Master strip + limiter | `master` | ruled | B438, B402, B435, B430 | `mix` | in |
| FX rack + slot contract | `rack` | in progress | B450, B439, B50, B281, B262, B393, B435, B429, B463, B508, B511, B513, B527, B529, B530, B538, B541, B561, B576, B577, B590, B597, B598, B600, B603, B605, B612, B626, B693, B694, B695, B696, B700, B701, B702, B710, B713, B714, B715, B716, B717, B718, B719, B720, B722, B723, B724, B725, B726, B727, B730 | `mix`, `seams`, `shell` | in |
| Shriek (formerly MAW) | `maw` | in progress | B318, B373, B374, B393, B433, B508, B527, B563, B565, B598, B619, B331, B626, B702, B703, B712, B721, B722, B730 | `rack` | in |
| Sluice | `sluice` | in progress | B328, B319, B321, B329, B337, B347, B353, B361, B369, B436, B273, B358, B359, B393, B510, B564, B565, B590, B612, B626, B697, B698, B699, B703, B712, B721, B722 | `rack` | in |
| Scape (reverb) | `reverb` | in progress | B421, B210, B393, B511, B513, B560, B561, B562, B626, B702, B703, B710, B711, B712, B714, B717, B721, B722 | `rack` | in |
| ECHO (delay, the sibling Echo) | `echo` | in progress | B425, B526, B386, B590, B626, B693, B694, B696, B699, B703, B712, B721, B722, B725 | `rack` | in |
| Bulwark compressor | `bulwark` | in progress | B421, B234, B423, B438, B450, B463, B626, B703, B712, B722 | `rack` | in |
| EQ | `eq` | in progress | B234, B210, B336, B579, B605, B626, B702, B703, B712 | `rack` | in |
| FX filter | `fxfilter` | in progress | B210, B288, B336, B567, B580, B626, B660, B703, B711, B712, B714, B730 | `rack` | in |
| Drive | `drive` | in progress | B210, B336, B579, B605, B626, B703, B712 | `rack` | in |
| Bulwark multiband + ATM (was OTT) | `ott` | planned | B423, B400, B393, B421 | `bulwark` | conditional |
| Kuramoto chorus | `kchorus` | post-1.0 | B401, B393 | `release`, `rack` | out |
| Mangle (crush module) | `mangle` | in progress | B592, B600, B626, B703, B712, B723, B724, B726 | `rack` | conditional |
| FX algorithm morph | `fxmorph` | in progress | B265, B394, B266, B352, B713, B714, B715, B591 | `morph`, `rack`, `engine2`, `sluice` | in |
| Patch model → state schema | `patch` | in progress | B263, B308, B258, B603, B612, B702, B703, B700, B701, B713, B714, B719, B720, B658, B641 | `shell`, `morph`, `modmatrix`, `mix`, `rack`, `engine2` | in |
| horde 2 plugin shell | `shell` | ruled | B398, B428, B429, B449, B305, B308, B306, B458, B603, B624, B628, B632, B636, B660, B702, B714, B718, B719, B720, B723, B724 | `seams`, `engine2` | in |
| Legacy freeze tag | `freeze` | built | B255, B308, B305, B456 | — | in |
| History tree | `history` | planned | B389, B84, B119, B122, B186, B222, B537, B577, B616 | `shell`, `patch`, `fxmorph`, `intent` | in |
| Testing apparatus | `testing` | in progress | B316, B324, B340, B344, B350, B381, B186, B457, B490, B498, B516, B517, B518, B519, B520, B521, B561, B576, B701, B694, B726, B727, B657, B705, B728, B729, B671, B675, B672, B673, B674, B677, B682, B684, B689, B690, B692, B718, B719, B720, B618, B622 | `engine2`, `gui3`, `wavetable` | in |
| Performance | `perf` | in progress | B441, B445, B323, B372, B375, B357, B262, B488, B551, B608, B609, B614, B627, B638, B648, B665, B667, B668, B669, B670, B684, B705, B728, B716 | `engine2` | in |
| GUI 3 + the screens | `gui3` | in progress | B302, B449, B432, B271, B322, B336, B261, B308, B531, B532, B536, B544, B545, B546, B548, B549, B553, B555, B556, B557, B558, B565, B578, B581, B582, B583, B584, B586, B587, B588, B589, B591, B593, B594, B595, B596, B616, B617, B628, B631, B636, B656, B697, B699, B711, B712, B715, B717, B721, B723, B724 | `shell`, `fxmorph`, `intent`, `modmorph`, `mix`, `maw`, `sluice`, `engine2`, `morph`, `rack`, `modulators` | in |
| Presets + factory library | `presets` | in progress | B395, B641, B709, B706, B728, B658, B645, B622, B261, B312, B349, B453, B130 | `history`, `testing`, `engine2`, `wavetable`, `morph`, `maw`, `sluice`, `reverb`, `echo`, `bulwark`, `eq`, `fxfilter`, `drive`, `gui3` | in |
| Blind-Spot Armor + security gates | `armor` | in progress | B448, B446, B430, B454, B455, B457, B505, B507, B535, B569, B570, B571, B671, B672, B673, B674, B679, B680, B681, B682, B685, B686, B690, B691, B692, B717, B718 | — | in |
| Conformance, distribution + legal | `distrib` | planned | B427, B428, B447, B412, B433, B432, B99, B471, B472, B474, B456, B719, B720 | `shell` | in |
| User manual | `manual` | in progress | B451, B629, B413, B583, B582, B640 | `gui3`, `engine2` | open |
| Random page (basic) | `random` | in progress | B578, B597, B634, B644, B653 | `patch`, `morph`, `modmatrix`, `rack` | in |
| 1.0 — the stability line | `release` | planned | B305, B327, B440, B426, B439, B452, B509, B409, B655, B728, B730 | `presets`, `gui3`, `perf`, `freeze`, `quant`, `sub`, `noise`, `stereo`, `master`, `mpe`, `mts`, `arps`, `distrib`, `armor`, `random` | in |
| Tonality integration | `tonality` | post-1.0 | B390 | `release`, `quant` | out |
| Microtuning | `microtuning` | post-1.0 | B390 | `tonality` | out |
| Granular module | `granular` | post-1.0 | B393, B13 | `release`, `rack` | out |
| Sampler | `sampler` | post-1.0 | B327, B330, B515 | `release`, `noise` | out |
| Complex arps, step sequencers, generators | `seqgen` | post-1.0 | B391, B539, B559 | `release`, `arps` | out |
| Vintage-textures FX module | `vintage` | post-1.0 | B444 | `release`, `rack` | out |
| Standalone application | `standalone` | post-1.0 | B411 | `release` | out |
| horde FX device | `fxdevice` | post-1.0 | B528, B697, B698, B713, B716 | `release`, `rack`, `sluice` | out |
| Noise oscillator | `noise` | in progress | B409, B327, B514, B515, B452, B707, B643 | `seams`, `engine2` | in |
| MTS-ESP client | `mts` | ruled | B431, B390 | `quant` | in |
| Simple arpeggiator (the sibling Arp) | `arps` | in progress | B391, B431, B539, B543, B550, B553, B558, B577, B599, B604, B610, B626, B703 | `quant`, `shell`, `history` | in |
| Archived engines | `archived` | parked | B330, B363, B292, B14, B6, B36, B44, B153, B154, B162, B249, B252, B647, B653, B655, B706, B709, B368, B372, B375 | — | parked |
<!-- parts-table:end -->

## The parts in detail

Each part: what it is · governing rows and ADRs · status · needs first · the human's open
decisions (collected again in [one list](#open-human-decisions)).

### Engine

**The new engine** (`engine2`). horde 2's engine, rebuilt from a user-level spec
(`specs/SPEC-ENGINE.md`) in a clean room: one instrument-wide voice per played note holding the
swarm oscillators, the sub and the noise oscillator (ADR-224 item 1). For 1.0 there are three
oscillators, and their swarm members read wavetables instead of blades (ADR-387, B655). The
wavetable member is built apart (`wavetable`, below); its last stages, S7 and S8, wire it into this
engine's member seam, which is built for three oscillators from the start (ADR-385 item 2, ADR-388
item 4). The instrument's laws are copied into the spec as normative math (ADR-224 A1), and eleven
reserved contracts leave room for what is still to come: the filters, the mixer's gain staging, the
pitch system, the modulator bank, the FX rack (RC-1 to RC-5, ADR-226 item 7), a source slot, host
tempo and transport, a GUI readout path, append-only parameters, a quality-tier hook (RC-6 to
RC-10, ADR-229) and history support (RC-11, ADR-229 A1). It is held to no JS parity: its
correctness is the ratified spec, its Layer-0 invariant suite and the human's ears on the bank
(ADR-224 item 8). The labs run it as WebAssembly; the JS twin is retired (ADR-223 item 4). This is
the "Scalpel and Horde Legacy engines combined" of the summary, built once, cleanly ("ideally I only
want to have to do one more engine refresh", ADR-223); since ADR-387 the blades in it are history
for 1.0.
- Governing: B494 (spec, tests, clean-room build, judgement), B493 (the rebuild audit), B497 (the
  clean-room tree and the test author's input data), B498 (the acceptance tests), B500 (the structure declaration for loupe's
  diagram), B502 (the two clean-room repositories), B514 (the sub and noise workshop), B516–B525
  (the clean-room independence audit's ten changes, ADR-247), B533 and B568 (the off-machine
  copies), B534 (spec provenance), B552 (the edge laws at the bank stage), B602 and B606 (rounds 50
  and 51), B608 and B609 (the CPU target; Standard's edges), B611, B613 and B618 (tests the suite
  owes), B614 (block overruns), B615 (the source slot RC-6 promises), B621 and B623 (FM free), B622
  (the no-click set after the factory patch session), B624 (the test plug-in for Live), B625
  (Collision chirps); since 2026-11-05: B627 (PF-3's chord, round 60), B628 (GUI 3 on the engine
  in the test plug-in), B632 (its pitch, automation and output tap), B635, B636, B640 and B643 (the
  morph in the plug-in and the rulings since), B655 and B658 (blades replaced; the integration's
  first decisions), B660 (Weir's filter, test-only), B667, B668 and B670 (C2a and the swarm
  speed-up probe), B675 (the clean-room repos pushed), B687 (the docs after ADR-387), B706 and B709
  (the blade archive and bake), B729. ADR-222 to ADR-232; the spec rounds 14 to 59 (ADR-237 to
  ADR-365, the engine-side ones among them); ADR-247 (keep the gate by default); ADR-328 (the
  morph, round 48); ADR-347, ADR-354, ADR-355 (the CPU pass and its target); ADR-366 (the test
  plug-in); ADR-370 (the morph before the remaining CPU work); ADR-377, ADR-381, ADR-383; ADR-387,
  ADR-388 (three wavetable oscillators); ADR-391, ADR-392, ADR-396 (C2a); ADR-406 (the bake);
  ADR-421 (the wavetable refocus).
- Status: **in progress, at the bank stage** (ADR-284), stages 1 to 8 accepted, each on the lead's
  rerun from a clean export (B494): stage 4 (the edges), stage 5 (the blades, ADR-253), stage 6
  (the sub and noise, ADR-268), ED-7 as a stage 5 amendment (ADR-271), stage 7 (modulation, morph
  and state, ADR-279), stage 8 (WebAssembly, ADR-280, ADR-283). "It worked" was written down
  before the bank stage as spec §10.6 (B522, ADR-284). The bank stage's rounds 39 to 42 are ruled,
  42 being the combined edge law (ADR-289, B552). The gate-relaxation ledger's retroactive rulings
  are in (ADR-288); B520 stays open on the owed engine-free checks. The differential report tool
  was built (B523, still OPEN) and deleted 2026-12-24 with the reference renders (B760).
- **Since 2026-11-05: the morph first, CPU as the human finds it, then the wavetable as the
  focus.** ADR-370 (2026-11-06) sends the morph to the builder ahead of the remaining CPU work,
  reversing ADR-354's order (ADR-347's "CPU pass first") for what remains, and CPU is fixed as
  the human finds it while playing. Build 8 of the test plug-in carries the builder's 1.0 morph, but the human heard
  no morph on it because the page sent no corner; GUI-59 directs the page to drive the plug-in's
  morph, and B636 is IN PROGRESS. Ruled since, rows still OPEN: structure follows its quantum
  boundaries (ADR-377, B635), amended so that the wavetable's corner tables blend in 1.0 (ADR-377
  A3, ADR-385); unison is 1–9 (ADR-381, B640); the on switches share one pick (ADR-383, B643).
  Modulation has had no engine code since 2026-11-06 (ADR-421). Since 2026-11-30 the wavetable is
  the focus (ADR-421): S7 wires it into this engine once S5b, INTEGRATION step 8 (S6, S6b) and
  step 9 (a SPEC-ENGINE round) are done, without waiting for this engine's modulation; the
  wavetable's modulation destinations are added when modulation exists (ADR-421 rulings 2 and 6).
  ADR-388 (B658, QUEUED) binds the engine side: osc 3's block at 0x8000, blade parameters a
  `retired` row class, and `osc3.on` in ADR-383's shared pick, which then has five sources.
- **CPU.** PF-3 on `be7105c` read PF-1 at 92.21 % of a core at 44.1 kHz, against the then 10.7 %
  target (ADR-366, ADR-354). PF-1 is now re-anchored to wavetable cells; PF-2 is judged with two
  oscillators on, reported with three, and ruled again after S5b (ADR-388 item 2). C2a's recorded
  baseline, at 48 kHz, is about 18.5 % of a core per whole oscillator, about 4x Serum 2; the table
  member fits its own 5 %, and the overrun is the swarm's whatever the wave source (ADR-392). On
  the 1.0 table path one oscillator is about 10.3 to 11.8 %, or 2.2 to 2.6x (ADR-396 A1). C2a's
  target is ruled after the builder's candidate 1 lands and the path is re-timed (B670, IN
  PROGRESS).
- **The test plug-in** plays the engine in Live (B624, ADR-366); its step (5), what the human
  hears, is with the human. GUI 3 runs on its bridge (B628, DONE), and Weir's SVF 12 is a test-only
  filter after the engine (B660, DONE). Its pitch, automation and output tap (B632) are OPEN, with
  an agent building.
- **The blade archive and bake.** The blade engine's archive has its tags cut, the clean-room
  engine's at `6cd98b5`; pushing them and publishing the release are the human's, and the proof
  run on clean checkouts is owed (B706, IN PROGRESS). The bake runs once, offline, on that frozen
  engine, into the wavetable library (ADR-406; B709, QUEUED, three presets done), and its
  listening batch is heard at the wavetable's checkpoint 3 (ADR-421 ruling 7).
- Acceptance (§10.6, ADR-284 item 4, ADR-354): the invariant suite, the hold-out resolved (B517),
  the capped A/B listening batch with no flag (ranked by B523), and the CPU condition; then the
  human's word. Then it replaces the composed engine (B494 (4)). The records do not restate how
  §10.6 applies after ADR-387: PF-1 is re-anchored to wavetable cells (ADR-388 item 2) and C2a's
  target is not yet ruled (ADR-396 A1).
- Needs first: `audit` (B376: the 19 rows round 2 deferred are spec Q31, ruled during the build);
  `wavetable` (S7 and S8 wire the member into the seam; ADR-385 item 2, ADR-388 item 4, ADR-421
  rulings 1, 2 and 6).
- Open: C2a's target per oscillator (1.5x, 2x or 3x Serum 2, or another; ADR-392 item 4, ADR-396
  A1, B670), and PF-2 again after S5b; two of ADR-421's held questions (whether checkpoint 4's
  cells and the baked states run with host automation instead of the global LFOs and routes or
  wait for step 11b; whether "today's engine" leaves out rounds 63 and 64); whether per-source
  taps and level sends go in 1.0, ruled on B716's measurement, paused with the FX work, and the
  SPEC-ENGINE round (X13, RC-1) waits on it (ADR-414); the rest of the CPU evaluation framework,
  still PROPOSED beyond its A1 (ADR-380); the spec's questions still open (§11.1, §11.2; this
  refresh did not recount them against the later rounds); the structure declaration's gaps that
  ADR-232 did not close (where the oscillators return to the host rate, where IF-1's per-note
  volume and pan act, who receives IF-1's load readouts; B500); the ledger's owed engine-free
  checks (B520, ADR-288); when the source slot is built, and whether a later engine may replace
  the swarm inside an oscillator (B615); what the human hears from the test plug-in (B624 (5));
  a QS-4 revision for after 1.0 (B729, PARKED).

**Wavetable oscillator** (`wavetable`), new since the last map. The swarm's only waveform source
in 1.0: the wavetable member replaces blades, and the plugin has three oscillators (ADR-387,
B655). Each swarm member reads a shared table set: four corner tables of 16 frames x 1024
harmonics, with per-octave levels crossfaded by pitch, blended by the morph position under the
Linear or Spectral log law (ADR-377 A3 put that blend in 1.0); each voice has its own frame
position (B649). Sync is always on, with a softness taper (ADR-389, B662 QUEUED). Phase modulation
runs any to any, with feedback, among the three oscillators (ADR-385 A1, B654 DONE). Tables are
saved as recipes. The spec is `specs/SPEC-WAVETABLE.md` and the contract `docs/wavetable/CONTRACT.md`
(B649). It came from pass 2 of the demo bank (B645) and QUADRANT, filed as a CANDIDATE reference
(ADR-384, B647). The member is built in isolation, in its own local repo, in stages S0 to S8
(ADR-385); this part owns that staged build, and `engine2` owns the engine it wires into.
- Governing: B647, B648, B649, B650, B653, B654, B655, B656, B657, B658, B659, B661, B662, B665,
  B666, B667, B705, B709, B728, B729. ADR-377 A3, ADR-384 to ADR-390, ADR-392, ADR-404, ADR-405,
  ADR-406, ADR-407, ADR-415, ADR-421 with A1 and A2.
- Status: **in progress**. WT-BUDGET is 5 % of a core per oscillator, 15 % for three (ADR-390),
  now at crossfade scheme (ii) (ADR-415 A1). S0 closed 2026-11-24 (ADR-407, B705); S1 closed
  2026-11-29; S2 closed 2026-11-30 at 41.5 % of WT-BUDGET (B728), re-read as "closed, independent
  check owed" because the builder's S2 code drew on the lead's references (ADR-421 A1 ruling 10).
  Two spec-only references ran the check, and it clears S2 once faults F-1 to F-4 are fixed
  (ruling 16): Linear takes one gain for the blend, as WT-16 says (F-1, ruling 13); a voice
  starting mid-interval keeps its slot's old level (F-2); IF-9's read count follows the latched law
  (F-3); -0.0 counts as a change (F-4). ADR-421 A2 adds S3's gates for F-1 and F-3, a similarity
  gate with hidden sources to keep builders off the lead's reference code, and core's FFT checked
  by direct sums. **Now S3:** lane 1 fixes F-1 to F-4 under the lead's gates. F-1's fix
  (`69d4546`) moved exactly two tier-1 scenarios, and only those two were re-frozen (A2 ruling 25,
  2026-12-06). The records give F-2 to F-4 no status beyond "the builder's to fix in S3".
- **The refocus, 2026-11-30** (ADR-421, B728). Three lanes: lane 1, the builder, S2 to S5b back to
  back; lane 2, a second builder, S6b (the eight factory tables and Basic shapes), then S6 (the
  library, with custom wavetable file import in 1.0, A1 ruling 8); lane 3, the lead, each next
  stage's gates. Four sign-off checkpoints: (1) S2 and S3, with bright-table glides (A1 ruling
  11); (2) S4 and S5a; (3) S5b, S6, S6b and the blade bake's listening (ruling 7); (4) S7 and S8,
  the plug-in in Live. Timed runs and listening batches move to the checkpoints; instruction
  counts still run at every stage. TABLECASTER is not in 1.0 (ruling 4, `docs/PARKED.md` 25), and
  the oscillator preset tier is one table with no settings (ruling 5). FX work pauses after B714
  S2's stage A (ruling 3); S2's stages B and C continue at low priority (A1 ruling 9).
- Acceptance (B728): each stage closed by its checks plus the lead's clean-copy `./verify`; each
  checkpoint's night within its shares and its listening batch heard with every note answered;
  the questions ADR-421 leaves unruled put at the checkpoint where each matters.
- Needs first: nothing in this graph. Its own last stages need `engine2`'s member seam and a
  SPEC-ENGINE round (INTEGRATION step 9), and its modulation destinations need modulation; those
  edges (to `engine2`, `modulators`, `modmatrix` and `gui3`) were dropped in this refresh to break
  cycles, and the order of work keeps the wavetable first (ADR-421 rulings 2 and 6).
- Open: the frame count, 16 (WT-1) until the human hears S2's blended sine-to-saw sweep (ADR-415
  ruling 1); under Linear, whether the frame position steps or ramps between control ticks,
  "Listen first, ask again", with 17 blind pairs waiting for the human and nothing built either
  way until it is ruled (A1 ruling 14); sign-off at each checkpoint; D2a, the loop default on
  tables (ADR-390, no later ruling); ADR-421's other held questions, each for its checkpoint;
  P-37 and P-38, the lead's proposals (ADR-415 A1); the rest of the third oscillator's block
  (morph keys, modulation destinations, GUI pages), which waits for its spec round (ADR-385 A1;
  B658 QUEUED).

**Engine audit and legacy roundup** (`audit`). Every control across the swarm core, the legacy
shell, the composed engine and SCALPEL, decided keep, lock, cull or merge. Then every Legacy
feature not yet in horde 2, approved or denied. The export is the provisional manifest
(ADR-186 §5(a)). Not to be confused with the rebuild audit of 2026-10-15 (B493), which is part of
`engine2`.
- Governing: B376, B377, B386, B416 (the round-2 view), B420 (the deferred tests), B312, B378.
  ADR-186, ADR-369.
- Status: **ruled**. Rounds 1 and 2 were decided by the human on 2026-10-02 (exports in
  `docs/audits/`), and the provisional manifest went to FOUNDATIONS (#104). The legacy roundup was
  ratified on 2026-10-03, settling all 156 items. At the review of 2026-11-05 its labs closed
  (ADR-369): the engine-audit lab, superseded by ADR-224 (B376), the legacy-roundup lab as done
  (B386), and the envelope-hierarchy lab, whose curve law is in the engine and whose hierarchy
  question lives in the envelope workshop (B377). B376 and B377 are still labelled OPEN. The 19
  deferred rows and envelope decision 1 are the new engine's spec Q31, built as proposed until
  ruled during the build (SPEC-ENGINE §11.1).
- Needs first: nothing in this graph.
- Open: spec Q31 (the 19 deferred rows, envelope decision 1's default curves), and B420's deferred
  tests (still OPEN).

**Composed engine** (`engine`), **superseded**. Two SCALPEL oscillators on horde's Kuramoto swarm,
with `docs/design/scalpel-horde-engine.js` as its golden. The human ruled it rebuilt from a
user-level spec, with parity to the JS no longer a goal (ADR-223, 2026-10-15), and for 1.0 the
wavetable member replaces blades, so SCALPEL becomes history (ADR-387, B655). Until cutover it
still plays in the playable preview (B458, ADR-215) under ADR-187 (ADR-223 item 6). Its frame
hold (D6) and steal fade (D7) landed as ledgered divergences (ADR-216); its default output is
12 dB lower (ADR-221); it may change its sound for speed when the change is heard A/B (ADR-220);
D9 and D10 are parked (ADR-223 item 5). Its open decisions moved: envelope decision 1 to spec Q31
and ADR-226 item 10; ADR-189's D1–D3 defaults, superseded by the new engine's spec (ADR-237 item
10). B382 is labelled OPEN and its other rows DONE. B327, B298, B252, B335, B310, B382, B355,
B458, B655.

**Edge correction** (`edges`), **superseded**. RULED 2026-10-14: option (d), a 32-tap
minimum-phase band-limited step table read with interpolation, with the research note's three
changes (ADR-222). Its build on the composed engine (B491, D10) is PARKED on a local branch
(ADR-223 item 5), and the ruling lives on as the new engine's ED rows (ED-1 to ED-6), built at
BD-8's stage 4. The edge-correction lab closed on 2026-11-05 (ADR-369, B383); B466's table-design
findings F3, F5 and F7 stay with the lead. B380, B383 and B470 (no gate runs the lab's
self-check) are labelled OPEN. B383, B380, B378, B491, B466, B468, B470, B474.

**Clean C++ port, phase 1b** (`port`), **superseded**. One C++ composed engine in `h2/engine/`,
ported against the composed JS. ADR-223 replaces the port with a clean-room build. `h2/engine/`
stays at parity (#889–#893, B385, labelled OPEN), its parity check wired into `verify full` (B405,
DONE), and plays in the preview until cutover; its deferred aliasing and zipper suites (B404,
labelled OPEN) are taken over by the new engine's invariant suite (spec §10.1, B498). The SCALPEL
port kickoff (B332) and the swarm-core lift (B379) are labelled SUPERSEDED. The spec counts 27
files and about 14,370 lines to retire at cutover (B494). Still open while the current engine's
gates run: `verify full`'s runtime of about 600 s (B406 item 4, a `./verify` edit and so a human
gate) and whether the floor's key-mismatch warning fails the gate (B406 item 5). B385, B405, B404,
B406, B379, B332, B378.

**Seam contracts and the readiness gate** (`seams`). An expectation contract per seam, a manifest
per engine, and a gate that refuses an incomplete manifest. This is the mechanism behind "all
relevant parameters will be made available to modulation" and "to morph".
- Governing: B276 (done), B233 (done), B277 and its gap rows B280–B283, B285, B286 (PROPOSED,
  never dispatched), B339, B586, B587, B588, B716. ADR-186 §5(a), §5(d); ADR-223; ADR-226 item 7,
  ADR-229; ADR-319, ADR-330; ADR-395; ADR-399; ADR-411, ADR-412; ADR-414.
- Status: **ruled; its first process is superseded.** B275 and its gap rows B278, B279 and B284
  are SUPERSEDED by ADR-186 and ADR-223 (B678, ADR-395, 2026-11-11); work still wanted returns as a
  new row citing the old one (ADR-395 item 2). FOUNDATIONS registered the schema (B339, open). The
  new engine's side is its manifest (SPEC-ENGINE §5.1) and RC-1 to RC-11. Open since 2026-10-29:
  one parameter table generated from SPEC-ENGINE §5 that every feature reads (ADR-319 item 4,
  B586), carrying parameters outside the engine (ADR-330); PA-8's live-when table (B587); shared
  memory weighed against mirror and confirm (ADR-319 item 3, B588). Since 2026-11-05 the
  GUI-to-engine seam is real in the test plug-in: the page talks to the clean-room engine over the
  bridge by a signed schema, and a control the engine can't act on is dimmed and still visible
  (GUI-46). The FX page is to draw its cards from the bridge's slot list by slot index, with a
  generic card for a module with no layout (B714 S1, ADR-411, ADR-412). Hosted modules: RC-7.4's
  division table binds them, a module that stores enums by name gets Arp's names map, Echo's Time
  is one knob on two host lanes, and A12 requires a zero-macro module's refusal (ADR-399). The two
  voice filters may run in either order, never a loop (ADR-414); per-source taps and level sends
  are measured first (B716, paused 2026-11-30 with the FX work, ADR-421).
- Needs first: `audit` (B376); `engine2` (ADR-229).
- Open: whether B277's readiness gate comes back as a new horde 2 row (ADR-395 item 2); the
  drafted rows for the LFOs, the matrix and the device settings in the one table (ADR-330, B586);
  shared memory against mirror and confirm, once B588's proposal is written; whether per-source
  taps and level sends are in 1.0, once measured (ADR-414 ruling 1, B716); the §12.7 form for a
  switch whose method depends on another key (ADR-399).

### Pitch

**Bend laws and glide** (`bend`). H1's pitch system: GlideCore's five laws on the bend lane and
the note lane, including the inertial mass-spring (the human's own concept), per-note bend under
the same law, and Glide From's three sources.
- Governing: B397, B504, B599, B632. ADR-096, ADR-097, ADR-102, ADR-103, ADR-180, ADR-225,
  ADR-226, ADR-232 (RATIFIED 2026-10-17 by the merge of #1117), ADR-237 item 9, ADR-290,
  ADR-344, ADR-348, ADR-370, ADR-371.
- Status: **planned**. The new engine keeps the pitch system upstream and reserves its contract
  (RC-3, ADR-226 item 7): it provides the per-note pitch input (IF-2) and the published sounding
  pitch (ADR-225 item 7), and never glides, bends or quantizes itself (ADR-232). **New since
  2026-11-05:** the test plug-in is getting a stand-in (ADR-370, B632, OPEN 2026-11-06, an agent
  building): MIDI and CLAP pitch bend at a fixed ±2 semitones, and each bank preset's glide
  played exactly as SPEC-ENGINE 10.3 states (exponential in log frequency, 95 % in the glide time,
  from the most recently started note; a chord glides each note from the one before), sent as
  IF-2 per-note pitch. It adds no travel law, quantizer or setting; those stay B504's (the lead's
  reading, open to overrule). The real system is still to come. B397 (OPEN) ports the lanes'
  laws and glide's units. **B504** (QUEUED, judged B677), the glide system in horde 2 (the human:
  "the glide system (particularly inertial spring mode with scale quantization) is a big part of
  what excites me about this synth"), carries forward poly glide, the four travel laws with the
  spring, scale quantization as a modifier, Glide From and the chord case, after the engine's
  stage 2, accepted on a pitch-system spec and lab. B504's per-patch bend range is also the one
  item B633 still lists before the modulation spec reaches the clean room, for MPE's member
  channels (ADR-371); round 62 itself is drafted meanwhile (B637, IN PROGRESS). Old patches'
  glide keys are kept unchanged until the pitch system exists (ADR-237 item 9). Ruled earlier:
  notes struck together glide from one another, as the bank was voiced, reversing ADR-285 ruling
  2 (ADR-348); under an arp, an `arp`-stream off and on at one sample count as overlapping and
  glide, and a host's butted notes do not (ADR-344, B599 OPEN), built when Arp's core lands. The
  silent spring (B57, the displacement source B397 lists) waits until after 1.0 (ADR-371 MQ12).
  Legacy rows B19, B21, B32, B57, B164, B173, B196 and B278 are SUPERSEDED (B678, ADR-395).
- Needs first: `engine2` (ADR-226); `seams` (RC-3, the reserved pitch-system contract).
- Open: do the bank's 22 poly presets that store a glide time glide by default? Still deferred by
  the human ("happy to save poly glide for another day"); B504 holds it. How mono treats the teed
  `direct` notes under an arp (B599, open after ADR-344).

**The shared pitch quantizer** (`quant`). Legacy's scale quantize (root plus a 12-bit mask)
becomes a service other FX and devices can call, with room for Tonality (B390). **In** for 1.0
(B391, OPEN; ADR-190 A5).
- Governing: B391, B554, B504. ADR-106, ADR-158, ADR-093, ADR-190, ADR-237, ADR-290. Status:
  **planned**; since 2026-11-05 the records add only status labels. Tonality itself is after
  1.0, but its seam room is required now (B390); the MIDI sidechain that sets the scale is after
  1.0 (ADR-237 item 8). Every modulation route into a pitch carries a Quantize toggle (ADR-290,
  B554, OPEN): when on, the destination's resulting pitch snaps to the global scale with the
  glide quantizer's hysteresis and minimum step time, so an LFO on pitch steps through the scale;
  the FX device's matrix offers the same toggle on FX-module pitch destinations. Built with the
  pitch system (RC-3; B504, QUEUED), which needs a pitch-system spec and lab. Legacy rows B21,
  B32, B88, B90 and B260 (the global scale setting B554 cites) are SUPERSEDED (B678, ADR-395).
- Needs first: `bend` (the quantizer is anchored on the bend lane, ADR-106; B554 is built with
  B504).
- Open: mixed quantized and unquantized routes into one pitch (the lead's reading is that any
  route's toggle snaps it; for the human with the lab, B554).

**MTS-ESP client** (`mts`). A basic MTS-ESP client (the 0BSD library, real-time safe), with a
stated precedence between horde's quantizer and scale and MTS-ESP. Ruled in on 2026-10-04 (B431):
"MTS-ESP microtuning in 1.0 is fine." It narrows B390: only this client comes forward.
- Governing: B431, B390. ADR-190. Status: **ruled**, not built; unchanged since 2026-11-05 but
  for status labels (B431 OPEN; B390 OPEN, judged B677). Needs first: `quant` (B431's
  precedence).

**MPE, aftertouch and MIDI basics** (`mpe`). Per-note pitch, pressure, timbre and slide reaching
the swarm, the mod matrix, morph and the voice law; channel aftertouch as a mod source; and the
musician basics: the sustain pedal (CC64, ship-blocking), an init patch, MIDI learn,
mono/legato/portamento modes and per-patch bend range.
- Governing: B388, B431, B429, B449, B633. ADR-161, ADR-162, ADR-097, ADR-149, ADR-190, ADR-224,
  ADR-226, ADR-282, ADR-371, ADR-421.
- Status: **planned**. **In** for 1.0 (ADR-190 A4): MPE arrives through CLAP per-note
  expressions, not the wrapper's MIDI proxy parameters (B429 item 5); channel aftertouch is in.
  **New since 2026-11-05:** MPE is a modulation source (ADR-371 MQ11). The human chose all four
  dimensions: pressure, slide (CC 74), per-note bend and lift (release velocity); release
  velocity was not chosen as a non-MPE source. Its member channels need B504's per-patch bend
  range, the one item B633 (OPEN) still lists before the modulation spec reaches the clean room;
  spec round 62 is drafted meanwhile (B637, IN PROGRESS). The lead's readings, open to overrule:
  pitch bend and MPE per-note bend start bipolar, other keyboard sources unipolar; IF-3 must
  publish per-note bend and lift (ADR-371). The modulation system has had no engine code since
  2026-11-06, and since 2026-11-30 the wavetable comes first: it is wired in as soon as S5b
  closes, and its modulation destinations are added when modulation exists (ADR-421; the
  `wavetable` part). Ruled earlier: in the new engine voices are addressed by note id, so MPE
  works (ADR-224 item 1); the sustain pedal and legato are engine behaviour (ADR-226 items 1, 3);
  velocity and aftertouch are modulation sources mapped by default (ADR-226 item 4;
  aftertouch's destination is spec X21). The musician basics are B431 (OPEN). B449 (OPEN, judged
  B677) requires MIDI input to stay independent of GUI activity. Once Arp's streams are built,
  the pedal holds `direct` voices only (ADR-282 item 1). Legacy rows B34 and B53 are SUPERSEDED
  (B678, ADR-395).
- Needs first: `bend` (ADR-097; the member channels' bend range is B504's), `modmatrix`
  (ADR-149), `engine2` (ADR-224), `modulators` (ADR-371 MQ11).
- Open: the MPE design (B388); which expressions reach the swarm and the blades is spec Q2,
  ruled during the build; the wavetable member replaces blades for 1.0 (ADR-387). The member
  channels' bend range (B504, through B633).

**Simple arpeggiator** (`arps`). A simple arpeggiator consuming the shared quantizer, built by
the sibling project **Arp** (ADR-264, B539), the home of note generation, which also owns
`seqgen` after 1.0. **In** for 1.0 (ADR-190 A5). "Arp" is a codename until B433's clearance.
- Governing: B391, B431, B539, B543, B550, B553, B558, B577, B599, B604, B610, B626, B703.
  ADR-190, ADR-264, ADR-267 A1, ADR-269, ADR-270, ADR-272, ADR-282, ADR-291, ADR-293, ADR-294,
  ADR-344, ADR-351, ADR-357, ADR-401, ADR-421.
- Status: **in progress**. **New since 2026-11-05:** Arp's state budget is ruled (ADR-401): a
  note processor's corner is held to 4,096 B, counted as Arp writes it (B577); the lead reads
  Arp's names map as counting in that figure (B604; open to overrule). Seq 16's whole-record
  count is reversed and Arp's 3,499 B figure still fits; Arp was told in seq 18 (B610, B703).
  Arp's seq 17 readings and its group change are still horde's to answer (B610). By the module
  cutoff, 2026-12-11, Arp's reply is due with its "save anyway" made unreachable and its own-part
  figure (B703, OPEN). The ingest survey put Arp at 6 to 8 sessions by its own estimate, or about
  4 without the blend (B626). On 2026-11-30 hosting new FX modules paused for the wavetable, with
  module mailboxes answered when replies are due (ADR-421); whether that covers Arp, a note
  processor, is not settled in the records. Arp spun up on 2026-10-21 and opened its M3,
  admission to horde. Ruled earlier: its 1.0 bar is `docs/proposals/note-processor-1.0-bar.md`, horde
  copies Arp's core in at Arp's V1, and its CPU sits in modulation's 2 % (ADR-269); notes reach
  chosen sources through a per-source stream selector, Direct, Chord and Arp, built with Arp and
  aiming for 1.0 as a recorded freeze exception (ADR-270, ADR-272, B543); the pedal holds
  `direct` voices only, triggers run with no keys held, and the user pattern rides per corner
  (ADR-282); the preset format (ADR-294, B550, OPEN); enums by name, with profile bounds and the
  named-scale control (ADR-351, B604); the pattern may follow the morph law, with a check before
  it ships (ADR-357, B610); an `arp`-stream off and on at one sample glide (ADR-344, B599). horde
  builds Arp's face and its undo: the lab and round 2 with Order and Pattern pickers and a
  pattern visualizer (B553, B558, ADR-291 item 4), and in GUI 3 a top-level button (GUI-10) and a
  page that starts from the lab, awaiting the human's word and merge (GB2, GUI-11). Two arps are
  after 1.0 (B559, PARKED; ADR-293).
- Needs first: `quant` (B391); `shell` (B539: horde's shell hosts it); `history` (B577: undo and
  branch rules for hosted-module state).
- Open: the Arp face's look on the GUI session's batch (B553, B558, GB2); the pattern blend's go
  or no-go once horde's CPU pass and the morph are done and Arp's measured A/B is in (B610,
  ADR-357); horde's owed answer to Arp's seq 17 (B610); automation values shifting when a stepped
  list grows (IF-11, B604, no ruling yet); the state ceiling summed across corners and modules,
  open until B612's host test (ADR-401, B577); undo and branch rules for hosted-module state, and
  enforcing Arp's append-only lists (B577).

### Modulation

**Modulators and envelopes** (`modulators`). The modulator bank: four LFOs with drawn shapes, smoothed
random and an envelope mode; ORBITAL; the Kuramoto LFO; the 2-D random for the XY pads; keyboard and
MPE sources. With it comes the envelope hierarchy: ENV 1 to 4, Override per source, and shapeable
stage curves. Together they deliver the mod page.
- Governing: B208, B226, B366, B370, B377, B253, B267, B126, B540, B541, B542, B556, B590, B594,
  B601, B630, B633, B637, B704, B708. ADR-165, ADR-161, ADR-162, ADR-224, ADR-226, ADR-235,
  ADR-255, ADR-266, ADR-267, ADR-326, ADR-334, ADR-349, ADR-370, ADR-371, ADR-375, ADR-378,
  ADR-379, ADR-399, ADR-403, ADR-421.
- Status: **in progress**. The labs are built (B208, B226, B366, B370, B377). The modulation system
  is ruled and drafted as spec round 62, Appendix E of SPEC-ENGINE (B637, IN PROGRESS). It is not
  yet built: the builder takes it after the morph. The human ruled B630's draft by poll on 2026-11-06
  (ADR-370, ADR-371 with A1). Four LFOs, each shared or per note, 0.02 to 40 Hz. Smoothed random is
  a kind. An envelope mode plays the shape once and holds its last point. Rate, sync, division and
  retrigger are host parameters. Sources add the mod wheel, pitch bend, keytrack and MPE's four
  dimensions. There are no envelopes beyond ENV 1 to 4. ORBITAL, the Kuramoto LFO and the 2-D
  random join 1.0 (MQ12, ADR-375 with A1). The 2-D random has Walk, Jump and Scatter, a no-glide
  setting, and in tempo locks to the bar. ORBITAL scales speed and energy per preset, has a switchable
  thermostat, and routes bodies 1 to 4. Its edge cushion is after 1.0. Its outputs are the lab's
  five plus acceleration and the angle's sine and cosine about the field centre, 34 sources in all
  (ADR-379 M4, A2, A3). Random LFOs get a strike choice and a travel stage (ADR-378). Per-note LFOs
  run in the engine, reversing RC-4 for them (ADR-379). Envelope timing stays as ruled: a stage's
  time is exactly when it ends (ADR-226 item 10). A source gets an envelope of its own only by
  Override, in a free envelope (ENV 2 to 4), so at most three, and Main shows all four (GUI 3's
  rulings GUI-47 and GUI-51). Tempo-sync divisions are SPEC-ENGINE RC-7.4 (ADR-326, B590), binding
  hosted modules too (ADR-399 ruling 2). Notices are still owed to some of them. Drawn shapes are
  the `modmorph` part (ADR-349, B601). Every modulator gets a visual and compact controls
  (ADR-334, B594). After 1.0: note-on randoms, the trigger timer and the MIDI gate (MQ12), and the
  path modulator, specified as E.10 (ADR-403, B704). Triggered switches are parked (B542).
  - The wavetable does not wait for this part. ADR-421 puts the wavetable's S7 before the engine's
    modulation; the clean-room engine's modulation stage has had no code since 2026-11-06. The
    wavetable's modulation destinations are added once modulation exists (ADR-421 ruling 2).
- Needs first: `engine2` (ADR-226; ADR-421 puts S7 before the engine's modulation); `bend` (B633
  item 3: the MPE member channels need B504's per-patch bend range, the one item B633 still has open).
- Open: B633's bend range; round 62's open items, the lead's proposed defaults (B637), including
  the fine questions of ADR-375 and ADR-378; the onset-scatter recommendation (B370; where it lives
  is spec Q13); whether B267's ORBITAL velocity source still stands now that ADR-379 fixes ORBITAL's
  outputs (B267 is still OPEN); LFO delay and fade (B708, QUEUED; the lead recommends closing it as
  covered by LF-13 and MS-17); X94, what a 1.0 build does with a later patch's unknown modulator,
  source or route (B704, SPEC-ENGINE 11.1); whether Main's envelope map button is the bank's map
  handle (GUI-47 ruling 3, the GUI session's reading, open to the human); the path modulator's X95
  to X100, before E.10 is built after 1.0 (B704).

**The mod matrix** (`modmatrix`). Routes (64 at most), depths, polarity and a curve per route, depth
wires, per-corner mappings with a per-patch loop setting, and targets beyond the engine's knobs: FX
module knobs, modulators' own settings and the morph position.
- Governing: B392, B207, B72, B270, B282, B532, B554, B630, B633, B637, B656. ADR-168, ADR-141,
  ADR-136, ADR-261, ADR-266, ADR-290, ADR-338, ADR-340, ADR-341, ADR-370, ADR-371, ADR-372,
  ADR-379, ADR-385, ADR-403, ADR-421.
- Status: **in progress**. The lab is built (B207). The matrix is ruled into spec round 62 (B637)
  and not yet built. Since 2026-11-06 (ADR-371): 64 routes at most. Each route has its own curve,
  and a new route starts linear. A new mapping takes its source's natural polarity. A macro meets a
  wall at a knob's end. A depth wire adds and stops at zero (ADR-372). Only global LFOs and the 2-D
  random may move the morph position (ADR-379 M5); MS-29 stands (ADR-385). Mappings are per corner
  in 1.0, reversing ADR-261 r3 and ADR-266 r4 (MQ17, and the GUI session's GUI-51): a mapping fades
  with the corner under Blend. Routes respect a source's on corners (ADR-379). Loops are a
  per-patch setting, defaulting to "Allow, one step late". Under the two refusing modes, a load
  that would close a loop drops the mapping with a warning (ADR-372; the GUI session's GUI-53).
  Allow's bound needs a Layer-0 oracle with a must-fail control (ADR-372's armor note). Where a
  route runs is automatic (ADR-379 M1). A per-note source into an audio-rate destination runs
  inside the engine, sample-exact; the rest run one control interval late. ADR-379 A1 widens the
  audio-rate destinations and adds a device setting that bars per-note sources on shared
  destinations. A pitch route carries a Quantize toggle (ADR-290, B554). Still standing from
  ADR-266: grid plus trace lanes, four polarity states, and depth a magnitude (superseding
  ADR-168's signed depth). Map mode is the fast write path (ADR-261, B532). GUI 3's Mod page is
  ADR-338, ADR-340 and ADR-341. B656 inventories the wavetable's modulation contracts. Its
  destinations are added once modulation exists (ADR-421). B57's spring displacement is
  superseded (B678, ADR-395); the silent spring is after 1.0 (MQ12).
- Needs first: `modulators` (B392); `seams` (B282); `audit` (inferred: the destinations are the
  audited parameter surface); `morph` (MQ17: mappings are per corner); `quant` (B554, ADR-290).
- Open: X93, a Control route on the morph position in 1.0 (MS-20 against MS-29 and IF-12; B704,
  SPEC-ENGINE 11.1); where the per-patch loop-mode control lives (GUI-53 leaves it unruled);
  whether checkpoint 4's cells and baked states run with host automation in place of the global
  LFOs and routes, or wait for INTEGRATION step 11b (ADR-421, held for that checkpoint).

**Modulator morph** (`modmorph`). How modulators and mappings behave across the morph corners.
Modulator settings take the morph modes (Follow, Quantum, Exempt). Drawn shapes are one point list
across the four corners. Mappings are per corner and fade with the corner under Blend, with loop
strictness a per-patch setting.
- Governing: B396, B601, B637. ADR-104, ADR-349, ADR-371, ADR-372, ADR-377, ADR-379.
- Status: **ruled**, not yet built. The workshop closed on 2026-11-06 (B396, ADR-372). A mapping only
  some corners hold fades with the corner, and opposite polarities cancel. A depth wire stops at
  zero. Loops between corners are the per-patch setting (refuse any, refuse inside a corner, or
  the default "Allow, one step late"), and the pad follows it. This replaces the cycle blocker
  the old plan called for. Modulator settings take only Follow, Quantum and Exempt in 1.0.
  Waypoints and region locks on them are after 1.0 (ADR-379 M6). M3, ruled in the reopened ORBITAL
  lab, flips along a quantum boundary rather than mixing. Storing an in-between shape as its own
  pattern is after 1.0 (ADR-379 A2). That matches ADR-377: what cannot blend follows its quantum
  boundaries. The morph's glide smooths a Quantum point's jump (MQ5). An LFO's rate, sync, division
  and retrigger morph like knobs, and drawn points stay patch state (MQ15). Drawn shapes (ADR-349,
  B601): up to 32 points across the four corners, per-point Quantum on trial. Round 62 meets round
  61's morph at per-corner depths and a global-only morph target (B637). It is built with the
  modulators' spec, after the morph.
- Needs first: `modmatrix` (B396); `morph` (B396; B637 meets round 61's morph).
- Open: whether per-point Quantum stands, after hearing it (B601), and ADR-349's open points; GUI
  3's morphable-LFO mock-up on the Mod page waits on the human (GB21).

### Morph and state

**Morph: editor, laws, quantum** (`morph`). The morph field over four corners. Morphable keys
blend (Count Two or Four, waypoints); in 1.0 Structural keys follow their quantum boundaries,
except the wavetable's corner tables, which blend. Also stepped morph glide, region locks, the
per-parameter Follow/Quantum/Exempt modes, corner presets and Save current sound, and horde 2's
per-parameter quantum draw.
- Governing: B631, B636, B635, B643, B585, B424, B557, B616, B308, B211, B235, B240, B268, B269,
  B28, B555, B133, B704. ADR-104, ADR-109, ADR-185, ADR-186, ADR-190, ADR-262, ADR-266, ADR-277,
  ADR-291, ADR-317, ADR-324 to ADR-328, ADR-369 to ADR-371, ADR-373, ADR-376, ADR-377, ADR-379,
  ADR-383, ADR-385, ADR-403, ADR-421.
- Status: **in progress**. ADR-370 sends the morph to the clean-room builder ahead of the
  remaining CPU work. B631 is still OPEN (the spec round in both clean-room repos, then the
  builder from items 34 and 35). The morph is being wired into the test plug-in (B636, IN
  PROGRESS); build 8 plays the builder's 1.0 morph, and GUI 3's Morph page driving it waits on
  the lead's rebuild and the human's ears (GUI-59, GB34). Round 61 is ruled (GUI-51, ADR-373):
  waypoints 8 per setting and 64 per patch, pins dormant under Quantum, Stepped or Count Two, X
  and Y as host parameters, mappings per corner (ADR-371), RAMPS dropped, corner presets from the
  patch and a user library. A preset saves the puck (ADR-376); only global LFOs and the 2-D
  random move the position (ADR-379).
- Structure: ADR-377 reverses ADR-317's Blend half. In 1.0 every Structural key follows its
  quantum pick through PA-5's brief crossfade, and setting sets go after 1.0 (B635, OPEN); the
  wavetable's corner tables are the exception and blend (ADR-385, ADR-377 A3). A source's on/off
  fades as a level under Blend and Stepped and switches at its boundary under Quantum (ADR-377
  A1, A2). The on switches share one pick, the fix for the Quantum drop-outs (ADR-383, round 64);
  B643 is still OPEN through delivery, the builder, the test author, the GUI session and a
  rebuild. ADR-388 item 4 adds osc 3's switch to that pick, five sources in all; like the rest of
  ADR-388's integration decisions it waits on B658's spec rework (B658 QUEUED).
- Still binding: stepped morph glide **in** for 1.0 (B424, ADR-190 A12); the mode menu (ADR-291,
  B557), its look kept as built (GUI-51); Appendix D (ADR-328) minus what ADR-377 moves after 1.0;
  the per-parameter quantum draw (ADR-325 X32). B585 stays OPEN after its lab closed (ADR-369),
  with the rack-contract round (RS-6.2, RS-6.3, RS-8.4) owed. B269 is DONE (B677). The morph rail
  (B133, SUPERSEDED) became the path modulator, after 1.0 (ADR-403, B704 PARKED).
- Needs first: `engine2` (ADR-370). This refresh dropped `morph`'s prerequisite on `modmatrix`
  (ADR-371 MQ17) to break a cycle; `modmatrix` keeps its prerequisite on `morph`, so the order
  puts modulation after the morph.
- Open: GN-40's Exempt readings wait for the morph round (ADR-371 A1), and the records do not
  say whether round 61 settled them; where the per-patch loop-mode control lives (GUI-53, GB31);
  a Control route on the morph position (ADR-403 X93); with morph off, whether the single table
  picker writes the audible corner's table (GUI-63's reading); held for its wavetable checkpoint,
  whether "today's engine" leaves out rounds 63 and 64 (ADR-421); the human's sign-off in the
  plug-in (GB34, GB36).

**Macros and the intent bus** (`intent`). Eight macro slots: four fixed intents (Tone, Space,
Time, Motion) that mean the same in every global preset, and four named slots that flip as units
across the morph grid (ADR-192); the resolver and its unbuilt routing half (per-corner mod
ranges). A hosted module's macro ranges are per snapshot corner and its mappings per patch
(ADR-188 A1).
- Governing: B443, B442, B270, B354, B453, B527. ADR-192, ADR-152, ADR-176, ADR-169, ADR-188,
  ADR-251, ADR-266, ADR-371, ADR-373, ADR-379, ADR-395.
- Status: **ruled**. The macros' build and the growl test wait on horde's resolver and the rack
  (B527). Legacy phase 3 (B170) and the old macro rows are SUPERSEDED (B678, ADR-395), so phase 3
  is no longer owed. B270 stays OPEN; ADR-371 MQ17 has since made mappings per corner in 1.0,
  each corner with its own depth per route. X and Y are two extra macro knobs (GUI-9), now host
  parameters (ADR-373). Module macros: no roles, curves lin/exp/log, a home value per slot
  (ADR-169 A3 to A5); the modify law per preset (ADR-251), read-only in horde's matrix (ADR-266
  item 3). A macro's end is a wall and each route gets a curve (ADR-371 MQ9, MQ10); a macro may
  not route to the morph position (ADR-379).
- Needs first: `morph`, `modmatrix` (B270).
- Open: the phrase list for slots 5–8 (ADR-192, still missing per GUI-9); approving the
  SPEC-INTENT-BUS amendment (ADR-192).

**FX algorithm morph** (`fxmorph`). FX morph between corners like the engine: every module
setting is a corner value, FX on/off follows the on-switch law, wires carry per-corner send
levels, and any topology change happens at the quantum boundary. How to shuffle per-corner
chains is still research.
- Governing: B713, B714, B715, B265, B394, B266, B352, B591. ADR-410, ADR-411, ADR-416, ADR-421,
  ADR-369, ADR-409, ADR-193, ADR-195, ADR-125, ADR-188, ADR-175.
- Status: **in progress**, paused behind the wavetable (ADR-421 ruling 3). ADR-410 (2026-11-25)
  rules the shape above; FX live in patches, old patches load dry, and a wire present at only
  some corners appears at the quantum boundary, so no two topologies sound together. ADR-411
  answered B713: feedback behind a toggle, off as true bypass, one pick per corner's wire set,
  and an equal-gain crossfade on a wire-set change. Spec round 67 is delivered to both
  clean-room repos; the module notices wait on FOUNDATIONS' field names (B713). B714's generic
  slot: S1 built, S2's stage A merged, stages B and C at low priority (ADR-421 A1), the rest
  paused; per-corner FX and the corner-preset FX load are stage 5 (ADR-416). The lab rounds are
  closed (ADR-369); B265 stays open as research.
- Needs first: `morph` (ADR-410); `rack` (B714 stage 5); `engine2` (ADR-410 ruling 4, round 67);
  `sluice` (ADR-188).
- Open: feedback's default and 1.0 policy, and FX slot picks under Quantum, both by ear in the
  test plug-in (ADR-411 rulings 1 and 3); whether ADR-193 D8's p and K tuning still applies now
  that topology changes sit at the quantum boundary (the records do not settle it).

**Patch model, becoming horde 2's state schema** (`patch`). One system for oscillator parts, FX
racks, mod banks, corners and globals, landing as a schema version of horde 2's state (ADR-186):
what a patch and a host save hold, and the per-corner budgets that bound them.
- Governing: B263, B719, B720, B713, B714, B603, B612, B700 to B703, B658, B641, B308, B258.
  ADR-186, ADR-277, ADR-291, ADR-294, ADR-359, ADR-376, ADR-382, ADR-388, ADR-401, ADR-406,
  ADR-410, ADR-411, ADR-416 to ADR-418, ADR-421.
- Status: **in progress**. The patch-model lab is judged DONE (B263, B677), but no ruling
  ratifies the model. Work survives sessions (ADR-418, B719): a save holds the current sound as
  absolute values, a restore is the host's state load, and edits before a host load are dropped
  (B720 DONE: pluginval's state-restoration failures 230 to 0). B719's stage A is merged; stages
  B and C continue at low priority behind the wavetable (ADR-421 A1 ruling 9), and the human's
  Live check on the AU and the VST3 is outstanding. FX are patch state (ADR-410, ADR-411, ADR-417).
  Budgets (ADR-401): 4,096 B per corner, Sluice 12,288 B, refused at creation, never on a knob
  move; B700 and B701 built, B702 open, module replies due 2026-12-11 (B703); the whole-state
  ceiling waits on B612's host save test (ADR-359 r2). Wavetable: retired blade rows keep frozen
  ids (ADR-388), the blade bake runs once offline and nothing blade-era loads (ADR-406), and the
  oscillator preset tier is a table only (ADR-421 ruling 5). Presets have three tiers (ADR-382).
- Needs first: `shell` (ADR-186); `morph`, `modmatrix`, `mix` (B263); `rack` (ADR-410);
  `engine2` (ADR-418).
- Open: ratify the patch model; the whole-state ceiling after B612; what the Live check shows
  about the initialised-but-silent window (ADR-418 ruling 10); whether a host-browser preset and
  a paste ask before applying Device values (the lead's reading, put to the human); how the three
  preset tiers are browsed (ADR-382, at the factory patch session).

**The Random page, basic** (`random`). Randomize architecture and parameters at each level (one
oscillator, the voice section, envelopes, FX routing, each FX module through its own interface,
the whole patch), chaos and amount bounding the next draw, locks and exemptions, mod mappings drawn
from rulesets, and randomization presets as full profiles. A basic page is **in** for 1.0; the
richer rulesets come after (ADR-312).
- Governing: B578, B634, B644, B597, B653. ADR-312, ADR-318, ADR-320, ADR-321, ADR-322, ADR-327,
  ADR-339, ADR-342, ADR-369, ADR-374, ADR-386, ADR-421.
- Status: **in progress**. The low end was ruled 2026-11-06 (ADR-374, B634 OPEN) after the human
  found random patches made "a limp noisy twang": an oscillator's randomize never flips its own
  switch, osc 1 is always on except in a sub-only patch, osc 2 is never alone, an oscillator the
  draw leaves off keeps its settings, blades are rare and simple at low chaos, and ENV 4 is a
  tight pitch envelope. The envelope selector moves only near the top of chaos and leans to osc
  1's envelope (ADR-374 A1, A2). These are built in the master and the shell (GB32). The
  roles lab merged as a lab (B644 DONE); random-lab waits for its next round (B578, ADR-369).
  TABLECASTER, a random wavetable generator, is a CANDIDATE (ADR-386, B653) and not in 1.0
  (ADR-421 ruling 4). Earlier rulings bind (ADR-318, ADR-320, ADR-321, ADR-327, ADR-339, ADR-342).
  The lead's reading, open to overrule: with blades replaced by the wavetable member for 1.0
  (ADR-387), ADR-374's blade rule needs restating for the wavetable; no ruling does so yet.
- Needs first: `patch`, `morph`, `modmatrix`, `rack` (ADR-312).
- Open: the tuning session's stand-ins (the simplicity prior and the chaos curve's low end, the
  chaos threshold, what random never touches, output safety on extreme draws, the envelope
  selector's numbers; B578, ADR-342, ADR-374, GUI-55); whether ENV 4's tight decay means zero
  sustain (GB32); the GUI session's readings of GUI-55 and ADR-374 A2, open to the human; the
  Randomize panel mock-up (GB21, GUI-38).

**History tree** (`history`). H1's history, re-earned on horde 2: a shell-owned snapshot tree,
gesture-level nodes, fork on restore. It must survive preset changes, morphing, modulation,
mapping changes, signal-flow changes and FX module edits, with B222's defects as regression rows.
- Governing: B389 (high priority), B577, B616, B537, B84, B119, B122, B186, B222. ADR-160,
  ADR-229, ADR-235, ADR-267, ADR-277, ADR-319, ADR-357, ADR-395, ADR-401.
- Status: **planned**. B389 (OPEN) is not yet re-earned in horde 2's plug-in. The legacy history
  rows are closed as DONE or SUPERSEDED (B677, B678, ADR-395). The engine reserves what history
  needs (RC-11, ADR-229 A1); its `core/api/history.h` gives snapshot and restore and is not wired
  yet. The tree stays in the shell, and at stage 8 it carries the corners itself, which RC-11.2
  leaves out (GUI-10 A1, B616). Ruled scope: ADR-235 item 2, ADR-267 A1, ADR-277 (B537 DONE);
  the morph toggle is a node (ADR-319) and the morph pad is not (ADR-357). GUI 3's History page
  is built on the shell's tree (GB3) and awaits the human's merge. FX wire edits are to be undone
  one gesture per drag (GUI-75), but the shell's routing has no undo path until the bridge
  publishes the wire model (GUI-75 A1, GUI-76 A2).
- Needs first, to be DONE: `shell`, `patch`, `fxmorph`, `intent` (B389). The PORT can start as
  soon as horde 2 has state ([Order of work](#order-of-work) A3).
- Open: the undo and branch rules for hosted-module state (B577); the human's merge of GB3's
  History page; the per-host measurement, owed when the system is built (ADR-235 item 2).

### Sources and routing

**The new Sub** (`sub`). A new sub oscillator, workshopped. The legacy Sub is not lifted as it is.
- Governing: B399 (the workshop row, SUPERSEDED, judged by B677, after B514 discharged it), B327,
  B282, B514 (the sub and noise workshop, DONE 2026-10-21), B643. ADR-178, ADR-190, ADR-224,
  ADR-225, ADR-246, ADR-255, ADR-258, ADR-260, ADR-263, ADR-268, ADR-377, ADR-383, ADR-395.
- Status: **in progress**. The workshop ran as B514, in 1.0 as a recorded exception to the freeze
  (ADR-246 item 4). Ruled (ADR-255): a mono sub following the lowest held note by default (also
  highest, newest, and a per-note mode), its glide from the pitch system; Coarse ±48 st; the
  classic ±1 pulse, its DC removed exactly after the drive (ADR-255 item 9 and A1); no noise wave;
  the bump with two extra harmonics, 2nd to 9th; three drive characters; its level on ENV 1 or
  ENV 2–4 from the source slot; 'harmonics' and 'ratio' pitch modes after 1.0, with a key
  reserved. Written as spec rounds 26–28 (ADR-258, ADR-260, ADR-263) and built in the engine's
  stage 6, accepted at `bc84ae4` (ADR-268). It is done when the new engine replaces the current
  one. Since 2026-11-06 its on/off follows the sources' rule: it fades by weight under Blend and
  Stepped and switches at its quantum boundary under Quantum (ADR-377 A1 items 5 and 6), and the
  sources' on switches share one pick (ADR-383, B643 OPEN). With the wavetable's third oscillator,
  `osc3.on` joins that pick, which then has five sources (ADR-388 item 4; B658 QUEUED). The legacy
  Sub rows are closed out (B678, ADR-395); the legacy audit item B282 reads PROPOSED. Its page in
  GUI 3 is done, GB9 with the Dial (GUI-35).
- Needs first: `seams` (B275); `engine2` (ADR-224).
- Open: nothing for the human.

**Noise oscillator** (`noise`). A plain noise oscillator, a 1.0 source separate from the
post-1.0 sampler (ADR-190 A6, answering B409's question).
- Governing: B409, B327, B514 (its workshop, by ear), B515 (samples after 1.0, the reservation in
  1.0), B452 (its design-lab row, DONE, discharged by B514), B643, B707. ADR-190, ADR-224,
  ADR-246, ADR-255, ADR-258, ADR-268, ADR-377, ADR-383.
- Status: **in progress**. Designed in B514's workshop and ruled (ADR-255): four sources (Clean,
  Crackle, S&H, LFSR), three optional stages in series (Resonator → Whisper → Wind), its own
  filter ahead of the shared filters, Stereo spread, a Pitch control (±48 st), its level on ENV 1
  or ENV 2–4 from the source slot. Written as spec round 26 (ADR-258) and built in stage 6,
  accepted (ADR-268). It will also play samples, AFTER 1.0, with its parameter ids, a source mode
  and a sample slot reserved in 1.0 (ADR-246, B515 OPEN; the `sampler` part). Its on/off follows
  the sources' rule under the morph (ADR-377 A1 items 5 and 6) and shares the one pick (ADR-383,
  B643 OPEN). New 2026-11-24: B707 (QUEUED) proposes an odd-harmonic Resonator mode, feeding back
  negatively over half a period so breath noise rings at the odd harmonics, as in stopped pipes;
  in the siku A/B on a held A5 the odd comb's breath read about 20 dB stronger at the
  odd-harmonic slots than the even ones, today's comb about 2 dB. The human hears the A/B before
  it is specified, and as a SPEC-ENGINE change it goes to both clean-room repos. Its page in
  GUI 3 is done, GB9 with the Weather (GUI-40).
- Needs first: `seams` (B275); `engine2` (it is a source in the voice, ADR-224).
- Open: whether B707's odd mode is in 1.0, after its A/B; whether it is a third setting of the
  Resonator switch (off, on, odd) or its own row, and which spec round carries it (B707). B515's
  1.0 part still owes a round-trip test with the reserved keys absent and present.

**Filters** (`filters`). Many types with a fidelity programme, placed by wires in one routing
graph (the two filters in either order, never a loop), Comb as a keytracked filter type, per-note
filters for keytracking. The DSP is built in Weir.
- Governing: B274, B287, B292, B566, B567, B574, B575, B580, B626, B659, B660, B714, B716.
  ADR-153, ADR-226, ADR-307, ADR-308, ADR-311, ADR-313, ADR-395, ADR-413, ADR-414.
- Status: **in progress**. The filter DSP is Weir's, a C++ repo of its own (ADR-307, B567 OPEN),
  its interface accepted with two changes (ADR-311); the FX filter module moves there too
  (ADR-313, B580 OPEN). The ingest survey of 2026-11-05 had Weir's filter core built and its
  module not started (B626). Since then Weir's SVF 12 plays per voice in the wavetable lab as
  WebAssembly (B659, merged #1474) and as a test-only filter after the engine in the test plug-in,
  off by default (B660, merged #1477). On B714's generic slot (S1 built) horde's adapter keeps
  Weir's −140 dB idle stop (ADR-413 ruling 3), and the test plug-in's FX page shows a Test filter
  card (GB40, GUI-74). Ruled 2026-11-26 in the GUI: the filters sit in one routing graph from the
  sources to Out, and a source's send into a filter is a level per corner (GB43, GUI-76); on the
  engine side the two filters run in either order or in parallel, never a loop, refused at write
  and at load (ADR-414 ruling 2). Per-source taps and level sends are measured first (B716, after
  B714 S3's node list, paused 2026-11-30 with the FX work under ADR-421), then ruled in 1.0 or
  after; the SPEC-ENGINE round (X13, RC-1), and with it the per-voice slot B660 waits on, waits on
  that ruling. Lab rounds 2 and 3 are done (B274, B287, B566); self-oscillation is PARKED (B292);
  the legacy rows B288–B290 and B303 are SUPERSEDED (B678, ADR-395). Owed in horde: one filter
  cost table re-measured quiet (B574) and ADR-307 carried into horde's own files (B575).
- Needs first: `seams` (B275); `engine2` (the slot and the published pitch, ADR-226).
- Open: whether per-source taps and level sends are in 1.0 or after, once B716 measures their CPU
  (ADR-414 ruling 1); round 3's rulings by ear: no filter type may add latency, R tracking's law,
  a comb zeroing its envelope amount, the routing matrix and a cost badge into the design system
  (B566); which types sound most wrong and which Weir builds first (B567, Weir's Q-002).

**True stereo** (`stereo`). A width equation, measured in a stereo lab: which parameters one width
control drives (per-voice pan, per-channel filter and delay offsets, modulator phase, swarm and
blade offsets, M/S), with a mono-compatibility guarantee. **In** for 1.0 (ADR-190 A9).
- Governing: B408, B414 (the research report, 2026-10-02, DONE). ADR-190, ADR-224.
- Status: **planned**; the lab has not started. `width-lab.html` is prior art (B407). Its shape
  is ruled for the new engine (ADR-224 item 3, audit Q25): swarm members stay mono sources panned
  across the field, each voice is a stereo pair through the filter slot, and true-stereo
  processing happens after the voice; no member is rendered per channel. The width candidates
  still name blade offsets; with the wavetable member replacing blades for 1.0 (ADR-387), the
  lead reads that candidate as the members' offsets, open to overrule.
- Needs first: `engine2` (ADR-224), `filters` (B408's candidates include filter offsets).
- Open: which width candidates belong in 1.0, and the mono-fold guarantee (B408; spec Q26, after
  the build).

**Mixer and routing** (`mix`). One routing graph from the sources through the filters and FX
modules to Out, by per-corner send levels, and the mixer page with meters and latching clip
warnings at every stage. The legacy crosspoint matrix is not ported (B386 item 11).
Every module carries the standard Input and Output Gain pair for gain staging (B435).
- Governing: B402 (the mixer and routing lab, OPEN), B225 (the legacy-era lab, built), B435, B23,
  B263, B499, B503, B549, B584, B616, B643, B714, B715, B716. ADR-088, ADR-175, ADR-230,
  ADR-231, ADR-235, ADR-272, ADR-329, ADR-333, ADR-383, ADR-410, ADR-411, ADR-414, ADR-421.
- Status: **in progress**. Gain staging (ADR-230 and A1, spec RC-2, RC-8): the make-up is a user
  control (default ×4) between the engine's output and the rack's first slot, and every stage,
  the rack input included (ADR-235 item 3), gets a gain, a meter, a peak hold and a latching clip
  lamp. Per-preset make-up is ruled (ADR-231, B499); the adaptive mode is QUEUED for its own lab
  (B503, after B402). The engine has no stage-gain or make-up rows yet, so the shell holds those
  gains (B584 OPEN), and a solo tap at every stage waits for the rack and mixer (B616 OPEN). In
  GUI 3 the mixer is one console for the whole chain, C1 (GB1, GUI-14, GUI-18). Ruled 2026-11-25
  (ADR-410): FX modules morph per corner, live in patches and route by real 0–100 % send levels
  per corner, ADR-088's crosspoint coefficient reused in horde 2, heard first in the test
  plug-in through one generic slot (B714). Off is true bypass, and feedback is built behind a settings toggle,
  its default after listening (ADR-411). The routing views are a ladder of separate wires over a
  send matrix (GB41, GUI-75), and every source routes on its own in one graph to the filters, FX
  or Out, the dry path a wire to Out, one make-up at the master (GB43, GUI-76). The Mix console
  draws that graph in the shell, MOCK until the bridge publishes real routing data (B715, after
  B714). The FX still take one summed engine input: per-source taps and level sends are measured
  first, then ruled (ADR-414, B716). Since the wavetable refocus (ADR-421 ruling 3) the FX work is
  paused after B714 S2's stage A, which is merged; S2's stages B and C continue at low priority
  behind the wavetable (ADR-421 A1 ruling 9), though B714's row still lists them as paused, and
  S3 to S6, and with them B715 and B716, wait. The wavetable adds a third oscillator, `mix.osc3`
  at voice offset 0x0013, and a fifth source in the shared on/off pick (ADR-388 item 4, B658
  QUEUED; ADR-383, B643 OPEN). The global signal flow lab waits on the human (GB38).
- Needs first: `sub`, `noise`, `filters` (inferred: the strips are the sources, the routing
  places the filters). B715 and B716 also follow B714's slot; that edge to `rack` is not drawn in
  the order of work, which drops it to break a cycle.
- Open: the make-up's range and the faders' laws (B402; ADR-230 A1 item 2); whether the adaptive
  mode ships, after its lab's A/B (B503); whether per-source taps and level sends are in 1.0, once
  B716 measures them (ADR-414 ruling 1); the feedback toggle's default and the 1.0 feedback policy,
  after listening in the test plug-in (ADR-411 ruling 1); when to open the global signal flow lab
  and which look it takes (GB38). Not settled in the records: how GUI-76's one make-up at the
  master sits with ADR-230's make-up before the rack.

**Master strip and limiter** (`master`). One instance of Bulwark's limiter face, never a rack
slot, the last stage before the output. The mixer page's master strip has limiter on/off,
Ceiling, Release, a gain-reduction meter, the clip latch, and a cut-only Volume.
- Governing: B438 (approved 2026-10-04, "master only for 1.0", DONE, judged by B677), B402, B435,
  B430. ADR-195 (Ceiling default −1.0 dBFS), ADR-190, ADR-203, ADR-226, ADR-230, ADR-275,
  ADR-292, ADR-409.
- Status: **ruled**. Bulwark mirrored the −1.0 default. The strip folds into the mixer lab
  (B402), and the clip latch reads the pre-limiter tap (ADR-203). With no peak guarantee in the
  engine (ADR-226 item 8), this limiter holds the device's peaks. Bulwark made it a true-peak
  limiter (measured on its material, not proven), allowed up to 1.0 % of a min-spec core, the
  master strip's slice growing to 1.5 %, its latency by 6 samples (ADR-275); B438 records that
  this overtook the older post-1.0 true-peak note. It is always in horde's output path, off only
  by the player's explicit choice on the master strip, with the clip latch reporting overs while
  it is off, and Bulwark's ATM may rely on it (ADR-292 item 1). Since 2026-11-25 the Master
  limiter has no retro glass and lives on horde's master or mixer page (ADR-409 ruling 3). The
  GUI's routing graph keeps one make-up gain, at the master, none per path (GUI-76), which the
  records do not yet reconcile with ADR-230's make-up before the rack. B438 reads both ways on
  Bulwark's unloaded CPU figure: its 2026-10-28 entry (Bulwark's ATM CPU notice) says it
  discharges that figure, and the next line says Bulwark still owes it. An always-on non-finite
  and range output guard, separate from any limiter, is B430 (OPEN).
- Needs first: `mix` (B438: the strip folds into the B402 lab).

### FX

The roster, as ADR-190 froze it: Shriek (formerly MAW), Sluice, Scape (the reverb), ECHO,
Bulwark's compressor, EQ, the FX filter and a simplified drive module are **in** (ECHO and
Bulwark confirmed by ADR-190 A8). Bulwark's multiband mode with the ATM preset is
**conditional**. The vintage-textures module and the granular module are **out**. Since then: EQ
and Drive are built in one sibling, Kiln, and the FX filter in Weir (ADR-313); the Kuramoto chorus
is **out** (ADR-313); Mangle aims for 1.0, so it is **conditional** (ADR-331). Every module meets
the module 1.0 bar (B439) by the module cutoff, Friday 2026-12-11 (ADR-236), or ships after 1.0.

FX began on 2026-11-24, with Scape after the engine in the test plug-in (ADR-408, B710); the human
heard it in build 14 (ADR-410). ADR-410 then ruled that FX morph per corner, live in patches and
route by real per-corner send levels, heard first through one generic module slot (B713, B714). On
2026-11-30 the human made the wavetable the focus (`wavetable`, ADR-421, B728) and chose "Finish A,
then pause" for FX (ruling 3): B714 S2's stage A went to a PR; B714's later stages and hosting new
FX modules pause; module mailboxes are answered when replies are due. The lead holds mailbox items
that need a ruling (B730). S2's stages B and C continue at low priority behind the wavetable
(ADR-421 A1 ruling 9). The records set no date for FX to resume and do not settle how the pause
meets the module cutoff. Ruled for every module meanwhile: 4,096 B of state per corner, Sluice
12,288 B, counting what the module writes (ADR-401), each module's own refusal due by the cutoff
(B703); each module designs its own glass, which the GUI session reviews against a rules list
(ADR-400, ADR-409, B712). The ingest survey of 2026-11-05 recorded how close each module was, by its
own estimate (B626). Every FX part except `ott` and `kchorus` now reads **in progress**.

**FX rack and the slot contract** (`rack`). What every module plugs into: one instance per module
type (ADR-172, ADR-193 D7), a slot contract for every type, cyclic topologies per sample
(ADR-175), the cost bench (B262); from ADR-410, one generic slot that hosts any module from its
pin, manifest and state-budget row.
- Governing: B450, B439, B50, B281, B262, B393, B435, B429, B463, B508, B511, B513, B527, B529,
  B530, B538, B541, B561, B576, B577, B590, B597, B598, B600, B603, B605, B612, B626, B693, B694,
  B695, B696, B700, B701, B702, B710, B713, B714, B715, B716, B717, B718, B719, B720, B722, B723,
  B724, B725, B726, B727, B730. ADR-172, ADR-175, ADR-128, ADR-190, ADR-193, ADR-195, ADR-201,
  ADR-202, ADR-203, ADR-218, ADR-234, ADR-236, ADR-237, ADR-242, ADR-251, ADR-254, ADR-257,
  ADR-267, ADR-294, ADR-295, ADR-300, ADR-309, ADR-330, ADR-332, ADR-339, ADR-343, ADR-344,
  ADR-351, ADR-359, ADR-399, ADR-401, ADR-402, ADR-408, ADR-410, ADR-411, ADR-412, ADR-413,
  ADR-414, ADR-416, ADR-417, ADR-419, ADR-420, ADR-421.
- Status: **in progress** (was planned), **paused** since 2026-11-30 (ADR-421 ruling 3). The
  contract stands RATIFIED on FOUNDATIONS' FX-operator ABI (B450, ADR-201). The generic slot
  (B714): S1 is built, with Scape and Weir on it (ADR-412, ADR-413); S2's stage A is built and
  merged (B718, B719 in part, B720; ADR-416, ADR-417); stages B and C continue at low priority and
  the later stages are paused; per-corner FX and the corner-preset FX load are stage 5 (ADR-416).
  ADR-411: feedback behind a settings toggle that prevents it, off is true bypass, one engine input
  in 1.0; per-source taps are measured first (ADR-414, B716, paused).
- Budgets and admission: ADR-401's figures, and Weir's 4,096 B (ADR-412); the contract table and
  the budget check are built (B700, B701, both rows still OPEN); the shell's creation check is owed
  (B702); B576's controls half, judging a pinned row's controls, is still OPEN (its budget half
  moved to B701). A4's window is re-ruled (ADR-402); Kiln's EQ and Drive and Scape are GREEN
  (B605, its row still OPEN), Mangle is GREEN (B726, DONE), Echo's adapter is owed (B694), and the
  slot rows wait on the shell (B398).
- Ruled since 2026-11-05: a keyed fixed row, a second id per slot (ADR-399, B693); RC-7.4 binds
  modules (B590); the slot's scope tap, horde tapping each slot's dry in and wet out (ADR-419,
  RS-4.13; contract text in progress, B723; build queued, B724); the meter beside the tempo and
  A11's by-key form (ADR-420; contract text done, build queued with B714's slot, B725). The GUI's
  routing is a ladder and a send matrix on one wire model, one graph from sources to Out (GUI-75,
  GUI-76); real routing data comes after B714 (B715). B597 and B598, both OPEN, are built at the
  rack's stage S4.
- Needs first: `mix` (inferred: the rack sits in the routing, B263's rack per side); `seams`
  (B281); `shell` (B702, and S8's shell links B714's library). Its edge to `patch` (ADR-410
  ruling 2) was dropped in this refresh to break a cycle, as were the edges to the rack from
  `seams` and `shell` (B714), `mix` (B715) and `filters` (B716).
- Open: feedback's default and 1.0 policy, by ear (ADR-411 ruling 1); FX slot picks under
  Quantum, each slot alone (the human's lean) or following the wire set, after listening (ADR-411
  ruling 3); per-source taps in 1.0 or after, once B716 measures them (ADR-414 ruling 1); the patch
  state ceiling, after B612's host save test and before S6 (ADR-359 r2, ADR-411 Q19); the
  slot-switch click ceiling by ear, A11 readings reported only until then (ADR-218); section
  12.12's P readings, before the scope tap is built (ADR-419, B724); reconcile section 12.5 with
  RS-5.6 and amend SPEC-MODULE-MACROS's base line, a protected path (B538, ADR-399 ruling 1); the
  RS-5.8 duplicate (B695, the lead's proposal); B530's overflow rule for the capped note-event
  list (ADR-257 A2).

**Shriek, formerly MAW** (`maw`). The three-stage saturator, FX-C, a hosted sibling module.
Renamed by the human on 2026-10-04 (B433); the part id stays `maw`. B318, B373, B374, B393, B433,
B508, B527, B563, B565, B598, B619, B331, B626, B702, B703, B712, B721, B722, B730. ADR-170,
ADR-092, ADR-190, ADR-237, ADR-251, ADR-257, ADR-292, ADR-300, ADR-302, ADR-332, ADR-343, ADR-401,
ADR-402, ADR-409, ADR-421. **In progress.** Needs `rack` (B318). Its extra snapshots go in a v2
blob under its 4,096 B (ADR-401); v2 is on Shriek main at 4,079 B with the fifth-snapshot refusal,
and horde's own test is owed when B702 is built (B722). ADR-402 admits its 2× half-band only at a
declared latency of 4 or less, measured when its adapter lands (B598); no admission adapter exists
for it, and B626 records its own estimate of 3 to 5 sessions. ADR-409 keeps it on the 80s
workstation, designing its own glass (B712) with GUI-58's bitmap glyphs and dither band; the GUI
session reviews each revision as it lands (B721), and horde's lab of its full GUI is parked
(GB14). Horde's vendored lock is to be re-vendored for `padX`, `padY` and seq 51's show fields
(B619, B722). Its seq 55 retires `s{n}.detail` and makes `damt` default 0, held while FX is paused
(B730). Earlier, still binding: ADR-237's three answers (B508), the modify law on its 13 factory
presets with the growl test owed against horde's resolver (ADR-251, B527), its own XY pad and
library (ADR-300, B563), its own macros from S4 (ADR-332), latency padded to its maximum
(ADR-343); its lab syncs at S4 (B331). Open: FX-C as a fixed post-stage or a slot, still listed
for the human in B318's text though the row reads DONE (the new engine builds a rack slot and no
engine insert until spec Q23 is ruled, after the build), and B318's other items; the slot's gate
duck on a hidden stepped key, where the lead reads "skip it once the key is inert", open to the
human's overrule (B722 item 6); taking or declining seq 55 when FX resumes (B730).

**Sluice** (`sluice`). The morphable FX network (dispersers, shifters, phasers, chorus), a sibling
project. One patch per module XY; different patches at horde's morph corners (ADR-188). B328,
B319, B321, B329, B337, B347, B353, B361, B369, B436, B273, B358, B359, B393, B510, B564, B565,
B590, B612, B626, B697, B698, B699, B703, B712, B721, B722. ADR-188, ADR-166, ADR-193, ADR-230,
ADR-236, ADR-237, ADR-267, ADR-302, ADR-305, ADR-306, ADR-314, ADR-339, ADR-359, ADR-369, ADR-400,
ADR-401, ADR-409. **In progress.** Needs `rack` (B510).
- Since 2026-11-15 Sluice designs its own glass, for horde's slot, the FX device and its
  standalone; horde's GUI session reviews each revision against a rules list without redrawing it
  (ADR-400 ruling 1; B697, B699), and revisions 1 to 3 await that review (B721). ADR-409 keeps it
  on the Game Boy Color, with GUI-58's sprite pips and hatched lane. With Sync off, Dotted and
  Triplet hide in horde (ruling 3); horde's GUI session finishes the pixel title and Sluice places
  it (ruling 4, B565). Its design source stays in Sluice's tree until a copy rule is decided with
  Sluice's code entering horde under Sluice D-094 (ruling 2; B698, BLOCKED; the hold, B358, B359).
- Its budget is 12,288 B per corner (ADR-359, ADR-401; B703); the shell's side of its load is
  B612 (OPEN), and the patch ceiling waits on that row's host save test. sluice-horde-lab is
  retired, superseded by GB13 (ADR-369). Owed by horde: RC-7.4's division notice (B590), and
  B564's manifest gate, a row on the retired lab. Its own estimate to ingest is 4 to 6 sessions
  (B626). Still binding: its XY and library run visible in the slot (ADR-236 item 7, B510); its
  pad X/Y morphs across horde's corners (ADR-314, ADR-339); randomize all four and revert
  (ADR-306); the make-up sits before the slots (ADR-230).
- Open: the copy rule (B698); how "a little harder to find" its XY and library are, settled with
  the slot UI, the human's lean being not hidden (B510); the lab's tails, B369, still OPEN though
  the lab is retired; ADR-193 D5 plans a per-module tail cap.

**Scape, the reverb** (`reverb`). Built as the sibling project Scape (B421); the first audible FX
module. B421, B210, B393, B511, B513, B560, B561, B562, B626, B702, B703, B710, B711, B712, B714,
B717, B721, B722. ADR-177, ADR-190, ADR-198, ADR-218, ADR-242, ADR-295, ADR-296, ADR-309, ADR-401,
ADR-402, ADR-408, ADR-409, ADR-410, ADR-412, ADR-413, ADR-421. **In progress.** Needs `rack`
(B714). ADR-408 put it after the engine in the test plug-in, test-only and off by default (B710:
admission GREEN at Scape `8350fb8`; the row still awaits the human's install and listening, though
ADR-410 records the human hearing it in build 14). The bridge carries its rows to the FX page
(B711, built, in PR). It moved onto B714's generic slot (S1): its host ids now read 0 to 1, so old
lanes drawn in its units need redrawing (ADR-412), and ADR-413 restored its tail check. A11's worst
click reads up to 5.80 dB, reported only (B561, ADR-218). Its state is 1,100 B; its patch text's
5,721 B worst case is to be refused at creation once the shell's check is built (ADR-401, B702).
ADR-409 moves it to the CAD blueprint, and its glass revision 1 awaits review (B712, B721). Its
in-meter and a held clip latch are B717, paused. Earlier: Era crossfades (ADR-296, B562); the
optional morph-position call (ADR-242, B513); 10.3 % with Decay automated, against the 4 % budget
(B511). Open: whether the 5.80 dB reading (Vintage to Clean) passes once the click ceiling is set
by ear (ADR-218, B561).

**ECHO** (`echo`). horde's standard delay, built as the sibling project **Echo** and hosted in
the rack: sync or time, L/R offsets, ping-pong, mid/side or standard, feedback, delay modulation
modes including repitch, and input, delay-line and output filters (the human's scope, ADR-249).
B425, B526, B386, B590, B626, B693, B694, B696, B699, B703, B712, B721, B722, B725. ADR-190,
ADR-142, ADR-201, ADR-249, ADR-399, ADR-401, ADR-409, ADR-419, ADR-420, ADR-421. **In progress.**
Needs `rack` (B694). ADR-399 answered its two briefs: Time is one knob with two host lanes, FX<n>
Fixed 1 for `time.ms` and a reserved second id per slot for `time.div` (B693); `time.div` moves to
RC-7.4's 22 rows with triplet and dotted toggles (B590); enums are stored by name; a zero-macro
module must refuse slots, as Echo does (B694, which also builds its admission adapter). Its prose
switch declarations fail A11 (B696). ADR-420 answered echo-005: the meter beside the tempo and
A11's by-key form, with Echo's test as acceptance (B725). Its state is at most 910 B, calculated
(ADR-401, B703). ADR-409 gives it the sonar scope, designed by Echo (B712), with GUI-58's pips;
its glass answers and re-vendor sit with the GUI session (B699, B721). Its own estimate to ingest
is 4 to 6 sessions (B626). "Echo" is a placeholder name until B433's clearance (ADR-249). Open:
the lead's PROPOSED parts of the keyed fixed row: the reserved id's name, FX<n> Fixed Alt, the caps
and A1's extra refusals (B693, B694).

**Bulwark compressor** (`bulwark`). The compressor face of the sibling project Bulwark (formerly
Dynamite), hosted in the rack; its limiter face is `master`. B421, B234, B423, B438, B450, B463,
B626, B703, B712, B722. ADR-190, ADR-195, ADR-198, ADR-218, ADR-234, ADR-275, ADR-292, ADR-401,
ADR-409, ADR-421. **In progress**: its M1 to M3 are closed, and M4, hosting in horde, waits on
horde; the 2026-11-05 survey found it ready by its own assessment, with nothing to build, beside
its human's outside review and B603 (B626). Its readiness notice is answered and the click ceiling
suspended (ADR-218; B463 open); its switch classes are ruled (ADR-234). Its factory state is at
most 1,191 B (ADR-401), and its notice of the landed budgets reads shipped (B703, B722). ADR-409
keeps the compressor on nixie tubes and neon bargraphs (21 keys, 48 with the CONDITIONAL
multiband), designed by Bulwark (B712); GUI-77 has its rows follow a switch's target through its
20 ms fades. Its master limiter is true-peak at up to 1.0 % (ADR-275), always in horde's path, off
only by the player's choice (ADR-292, B438), with no glass (ADR-409). Needs `rack` (B450). Open:
whether ADR-236 ruling 3 ("CPU never cuts a module") bears on a CONDITIONAL mode's CPU slice,
Bulwark's Q7, waiting on the human with Bulwark's bar result (B722 item 9).

**EQ** (`eq`), **FX filter** (`fxfilter`) and **Drive** (`drive`). The three simple FX modules
(ADR-190 A7). EQ is the parametric EQ of FX lab round 2 (B234); comb and notch are filter types,
not modules (B288); drive is separate from Shriek so it can sit before and after another module.
B210, B234, B288, B336, B567, B579, B580, B605, B626, B660, B702, B703, B711, B712, B714, B730.
ADR-190, ADR-172, ADR-235, ADR-237, ADR-273, ADR-307, ADR-313, ADR-351, ADR-401, ADR-402, ADR-409,
ADR-410, ADR-412, ADR-413, ADR-421. **In progress** (all three were planned). Each needs `rack`.
EQ and Drive are built in Kiln to the rack-slot contract (ADR-313, B579). Drive's IIR half-band
failed ADR-351's literal causality clause, so the human re-ruled A4's window (ADR-402); at Kiln
`45c8b36` both are GREEN with every control fired (B605, its acceptance met, the row still OPEN),
and Kiln agreed. Their states stay at the declared 1,359 B (EQ) and 512 B (Drive); EQ's longest
patch text, 15,590 B, is refused at creation once horde's check is built (ADR-401, B702). Weir
wraps its own filter types as the FX filter (ADR-313, B580, OPEN) and provides the voice's filter
slot (ADR-307, B567); its SVF 12 plays as a test-only filter (B660, DONE) and now runs on the
generic slot (B714 S1); the module's admission is not yet on record. Weir's budget is 4,096 B
per corner (ADR-412 ruling 4). Glass, each designed by its module (ADR-409, B712): EQ on the
vector monitor, dark on every scheme (GUI-77); Drive and the FX filter share the house screen.
Hosting all three waits with the paused FX work. Open: the names, which the human picks from the
FX-screens workshop (ADR-237 item 12, B336); whether horde takes Weir's 5 ms per-sample ramp for
`fxfilter.mix`, and when, held while FX is paused (B730).

**Bulwark multiband and ATM, was OTT** (`ott`). Not a module of its own: a multiband mode of
Bulwark's compressor, with ATM ("above the maximum") as a factory preset (the human, 2026-10-04,
B423). B423, B400, B393, B421. ADR-190, ADR-195 (band count is flip-class, never summed in
parallel with an unphased branch), ADR-292, ADR-401, ADR-409. **Planned**, **conditional**: in if
it meets the module 1.0 bar (B439) by the module cutoff. Needs `bulwark` (B423). Bulwark replaced
ATM's band with the OTT model's structure, whose hits can overshoot after quiet passages; ATM may
rely on horde's master limiter (ADR-292 item 1), and horde plans the slot's tail handling for its
new worst case. ATM's goldens don't move under the 4,096 B budget (ADR-401, the lead's reading).
Its glass is Bulwark's nixie, 48 keys with the multiband mode (ADR-409); the lead's reading, open
to overrule, is that if multiband is ruled in and the nixie cannot hold its view, that comes back
to the human.

**Kuramoto chorus** (`kchorus`). B401 (the module and its lab, not started), B393. ADR-190 A3,
ADR-313. **Post-1.0**, **out**: the human left it out of 1.0 on 2026-10-29 ("We can leave the
kuramoto chorus out of 1.0", ADR-313), so ADR-190 A3's condition is moot; moving it into Sluice
was rejected. Needs `release`, `rack`.

**Mangle** (`mangle`). A seven-mode crush FX module (period lock, delta mod, fixed-point filter,
phase crush, top-N partials, LPC, classic crush) behind one control contract (Poverty,
Character, Residue, Mix), built as the sibling project Mangle to the rack-slot contract. B592,
B600, B626, B703, B712, B723, B724, B726. ADR-309, ADR-330, ADR-331, ADR-344, ADR-401, ADR-409,
ADR-419, ADR-421. **In progress**, **conditional**. Needs `rack` (B592). Spun up and ratified on
2026-10-30 (Mangle D-001, D-003); it aims for 1.0: hosted by the module cutoff, or moved after 1.0
by the human's ruling. At the 2026-11-05 survey it was 8 to 12 sessions out by its own estimate,
with 1 of 5 modes real (B626); ADR-409's map also counts five modes against ADR-331's seven, and
the records do not reconcile the counts. Its admission adapter merged on 2026-11-30 (B726, DONE):
GREEN at Mangle `6577df4`, A1 to A20 with every control fired, the slot rows waiting on B398.
Its writePatch refusal is due by the cutoff (ADR-401, B703). Glass: the Phosphor CRT terminal,
designed by Mangle (ADR-409, B712); its glass answer asked who supplies a scope's audio, and the
human ruled that horde taps each slot's dry in and wet out (ADR-419, B723), built under B724,
queued after B714 and B715. Mode is a flip-class key with a declared 10 ms crossfade (ADR-309,
ADR-330); its frame and lookahead latency is not admitted in 1.0 (ADR-344, B600, still OPEN).
Open: hosted by the cutoff or moved after 1.0; hosting is paused under ADR-421 ruling 3, and how
that meets the cutoff is not settled in the records.

### Shell, quality and presentation

**horde 2 plugin shell** (`shell`). A separate product with all of its identity new (CLAP id
`com.mindlathe.horde`, a new AU subtype, its own bundle, pkg identifier and preset root, the
vendor "Mindlathe"). Parameters are generated from manifests into a committed lockfile; the state
carries a schema version from day one; it carries the stability line.
- Governing: B398 (planned), B428 (frozen identities from the first release), B429 (process,
  tails and the wrapper boundary), B449 (R1–R11: MIDI input never stalled by GUI activity), B305,
  B308, B306, B458 (the playable preview), B624 (the new engine's test plug-in), B628, B632, B636,
  B660 (what the test plug-in carries), B603 and B702 (state budgets enforced at creation), B714
  and B718 to B720 (the generic module slot and B714 S2's stage A), B723 and B724 (the scope tap).
  ADR-186, ADR-197 (a clean break from legacy saved state), ADR-200, ADR-207, ADR-209, ADR-211,
  ADR-215, ADR-223, ADR-229, ADR-235, ADR-282, ADR-366, ADR-401, ADR-410, ADR-417, ADR-418,
  ADR-419, ADR-421.
- Status: **ruled**. The B398 skeleton is still OPEN, planned; its AU manufacturer code `Mndl` is
  ruled (B398). Its work runs ahead of it in throwaway shells. The first preview, a thin plugin
  around the current C++ engine, was built and installed 2026-10-12 (B458, ADR-215), deliberately
  not the skeleton. The second, the new engine's test plug-in for Live (`horde ENGINE PREVIEW`,
  B624, ADR-366, OPEN with the human), is deleted when B398's shell exists. Since 2026-11-05 it
  carries GUI 3 on the engine over a bridge (B628 done; the page side's follow-ups in progress, the
  GUI session's GB26 and GUI-46), the morph (B636 in progress; GB34 built, GUI-59),
  pitch bend and the bank's glide (B632, open, an agent building), Weir's SVF 12 as a test-only
  filter (B660 done), and one generic module slot, a library S8's shell will also link (B714 in
  progress, ADR-410).
  - **B714 S2's stage A**, built 2026-11-28 to 30: RTSan of the swap read 0 violations (B718
    done, ADR-417); the host is told after every load, and pluginval's state-restoration failures
    went from 230 to 0 (B720 done). Work survives sessions only in part (B719 in progress,
    ADR-418 and A1): built are H1 to H3, the default preset from creation, edits before a host
    load dropped, the rescan after a load and three clap-wrapper patches; not built are stage B
    (a save holds absolute values; a save holds a preset change that is due; H5) and stage C.
    Stages B and C continue at low priority behind the wavetable (ADR-421 A1); the human's Live
    check on the AU and the VST3 runs after the PR merges. What only the shell holds of ADR-418
    is judged with the shell's acceptance (ADR-418).
  - **Budgets** (ADR-401): 4,096 B per corner for every hosted module, Sluice 12,288 B; the
    shell's creation check and its 64 B name and 32 B label caps are B702 (open).
  - **The scope tap** (ADR-419): each slot's dry in and wet out is tapped for module screens; the
    contract is B723 (in progress), the build B724 (queued).
  - Still binding: ADR-186's identity, ADR-197's clean break, the CLAP id (ADR-235 item 5),
    flush-to-zero (ADR-211), the latch-and-report output guard (ADR-209), the thread-handoff rules
    (ADR-200) and the host-boundary checks (ADR-207). It hosts the new engine (ADR-223) and Arp
    (ADR-282). Owed with B398: B428, B429, B449.
- Needs first: `seams`; `engine2`.
- Open: which spec the rest of horde 2 (the shell, the rack, GUI 3) answers to (B308 M2); the
  engine's is `specs/SPEC-ENGINE.md` (ADR-224 item 8). Ratifying the shell acceptance list with
  B398 (ADR-209, package P17). Confirming or overruling the scope tap's open readings in §12.12
  before B724 is built (ADR-419). A ruling on the window where a unit is initialised but silent,
  once the Live check's host session log shows which window Live uses (ADR-418 A1 ruling 10).
  Whether a host-browser preset and a paste, now counted as host loads, should ask before
  applying Device values (ADR-418, the lead's reading put to the human).

**Legacy freeze tag** (`freeze`). The human cuts the legacy tag; CI archives the universal signed
bundles; old projects depend on that archive, not a rebuild (ADR-186 §2). Legacy sessions stay on
the old system (ADR-197).
- Governing: B255, B308 (H1, H5, M4), B305, B456. ADR-186, ADR-207, ADR-208, ADR-209. Status:
  **built** (2026-10-17). The tag `v0.9-legacy` was cut on main `57d61f9`; CI built, signed
  (ad-hoc) and drafted the release; the human published it. Its five assets (the macOS universal
  pkg and zip, the Windows x64 zip, the SBOM and SHA256SUMS) are the legacy plugin of record. A
  side-by-side test identity exists for trying legacy changes without replacing the installed
  plugin (B456). Deleting legacy from main waits on the human moving their own work (ADR-186
  item 6). Needs first: nothing in this graph.
- Open: nothing. (The real-blob corpus of B308 H5 is skipped: ADR-209 item 11.) Unchanged since
  2026-11-05.

**Testing apparatus** (`testing`). The patch-space gauntlet, the blind listening passes, the
aliasing metric, the Serum 2 reference test, the C++ quality suites, the nightly runner and
`./verify`'s CI legs, the hosted-module admission harness, GUI 3's browser check, and the stage
gates of the isolated wavetable build.
- Governing: B316, B324, B340, B344, B350, B381, B186, B457, B490, B498, B516 to B521, B561,
  B576, B701, B694, B726, B727 (admission), B657, B705, B728, B729 (the wavetable build), B671 to
  B675, B677, B682, B684, B689, B690, B692 (the nightly, CI and the audit's rows), B718 to B720
  (the shell's stage A), B618, B622. ADR-187, ADR-209, ADR-227, ADR-247, ADR-385, ADR-391 to
  ADR-394, ADR-397 to ADR-399, ADR-401, ADR-402, ADR-405, ADR-407, ADR-413, ADR-417, ADR-418,
  ADR-421.
- Status: **in progress**. Since 2026-11-05 the apparatus grew around the wavetable build, the
  audit's CI batch and the shell.
  - **The wavetable's stage gates** (ADR-385; the stages are under `wavetable`). Since ADR-421
    instruction counts run at every stage, and timed runs and listening batches at the four
    sign-off checkpoints. S0 built the harness and S1's gates (B705, ADR-407). S2's independent
    check, two spec-only references, ran 2026-12-04 and clears S2 once faults F-1 to F-4 are fixed
    in S3 (ADR-421 A1); a similarity gate and compiled-only references keep builders off the
    lead's reference code, and the lead's gates for F-1 to F-4 are built on branch `lead-p65`,
    their 8 reds the builder's faults (ADR-421 A2, B728). S3's click check is judged on QS-4's
    sine probe and prints its blind spots, about 1 in 10 planted steps missed on a held
    16-harmonic C6 saw; QS-4's revision is after 1.0 (B729). Fidelity runs against tables
    exported from another synth are planned (B657).
  - **The nightly and CI.** The nightly is installed and was first green on both runners
    2026-11-12 (B671, ADR-393), the Linux job at 180 min (ADR-397); the CI batch B672 to B674 is
    under `armor`. ADR-393 also ruled that the human pushes both clean-room repos, the lead's
    roundup counting each one's unpushed commits until zero (B675, done), and that records ride as
    the last commit on the work PR they record. Of the audit's carried rows (ADR-398), this part
    holds B684, B689 and B690, all OPEN; the weekly audit is paused until B683 to B690 are each
    DONE or WONTDO. B692 (two lab gates red on a busy machine) waits on the human.
  - **GUI 3's browser check** runs in `./verify fast`, a HOLE without a browser, and holds Main's
    fit (the GUI session's GUI-44, GB24 and GUI-73).
  - **Admission.** Green on Scape main (B561). B576's controls half (a pinned row's controls
    judged on every row) stays OPEN and bites on the next pin; its budget half moved to B701
    (ADR-401), where each module's budget is read from one table, built with its acceptance met
    on the lead's reading, the row still OPEN. A4's window is ruled (ADR-402); A12's zero-macro
    refusal is ruled (ADR-399), its build B694 open. Mangle is admitted (B726); B727 is open.
  - **The shell's stage A** (B714 S2, under `shell`): B718 and B720 done; B719's stage A built
    with save-reopen-compare tests and plants.
  - Carried from before: the clean-room suite written from the spec alone continues (B498); the
    click detector stays at k 10 (ADR-227, B490); ADR-247's independence apparatus (B516 to B521)
    is open.
- Needs first: `engine2` (B498); `gui3` (its browser check); `wavetable` (B705).
- Open: B381's stage 2, Serum through the offline AU host: the human's review and presence at the
  first Serum load, `--preset` or parameter ids, the reference renders list and the stage-4
  engine choice (Serum 2's CPU is already measured through `tools/au-bench`, ADR-391 A2,
  ADR-392). B692's fixed time limits under load: scale them, raise them, change `./verify`'s
  concurrency, or rerun when quiet. Sanctioning the lead's drafted ACCEPTANCE text for line 3 and
  L0-18 (B689). The Live check of saves and reopens on the AU and the VST3, and a ruling on what
  its session log shows of the initialised-but-silent window (B719, ADR-418 A1).

**Performance** (`perf`). CPU of the C++ engine against the B439 budget (sources ≤ 34 % of a
min-spec core for 8 voices; CPU is Layer-E, never a gate, ADR-187 §8) and of the wavetable
oscillator against WT-BUDGET and the C2a remainder; the voice limit, oversampling as a quality
option, a WASM build for the labs, R2 and R3, FX cost, and the CPU evaluation framework.
- Governing: B441 (the CPU campaign), B445 (os 1 default, os 2 HQ), B323, B372, B375, B357, B262,
  B488, B551, B608 (the new engine's target), B609, B614 (block overruns), B627, B638, B648,
  B665, B667 to B670 (the wavetable's cost and C2a), B684, B705, B728, B716. ADR-187, ADR-191,
  ADR-209, ADR-220, ADR-225, ADR-280, ADR-283, ADR-284, ADR-289, ADR-347, ADR-354, ADR-355,
  ADR-366, ADR-368, ADR-370, ADR-380, ADR-385, ADR-387, ADR-390 to ADR-392, ADR-396, ADR-398,
  ADR-404, ADR-407, ADR-415, ADR-421.
- Status: **in progress**. The CPU question moved to the wavetable, which replaces blades for 1.0
  (ADR-387).
  - **WT-BUDGET** is 5 % of a core per oscillator, 15 % for three (ADR-390, from B648's timed
    run). ADR-390 set it at crossfade scheme (iii); ADR-415 A1 moved the build to scheme (ii)
    with the budget unchanged. Every stage counts instructions; timed runs and listening move to
    the four checkpoints (ADR-421). S0's night read 4.918 % of a core (B705, ADR-407); S1 read
    24.9 % of WT-BUDGET on its night, within its 35 % share judged at the declared Linear
    strategy (ADR-404, ADR-407 A1); S2 closed 2026-11-30 at 41.5 % of WT-BUDGET (B728), its brief
    putting the rebuild's CPU fit first (ADR-415 A1).
  - **C2a**, a swarm oscillator apart from its member reads, costs 13.5 % of a core, about 18.5 %
    per whole oscillator with WT-BUDGET's read, about 4x Serum 2 (ADR-392), timed with ADR-391's
    contamination check (B668). On the 1.0 table path a whole oscillator is about 10.3 to 11.8 %,
    2.2 to 2.6x Serum 2 (ADR-396 A1). Its target is ruled after the builder's candidate 1 and a
    re-time (B670).
  - **The clean-room engine.** ADR-370 reverses ADR-354's order for what remains: the morph
    comes before the remaining CPU work, CPU is fixed as the human finds it playing, and 10.7 %
    stands (B608), against which ADR-366's PF-3 run on `be7105c` put PF-1 at 92.21 % at
    44.1 kHz. PF-3's chord is kept in range (ADR-368, B627); block overruns are ruled
    (B614, ADR-362); PF-10 is reported, never a gate (ADR-355). B488's 15 % stays the current
    engine's target (ADR-354).
  - **The framework.** The CPU evaluation framework is PROPOSED (ADR-380); its A1 ruled the Mac's
    instruction count, tier 1 at -120 dBFS, the 2 to 6 am window and token caps. A 3 %
    instruction-count gate in `verify full` is ruled, its variance measured first (ADR-398, B684
    open).
  - Standing: os 1 default, os 2 HQ (ADR-191); never a wall-clock gate (ADR-209 item 10); up to
    64 voices preallocated, default 16 (ADR-225). Per-source taps and level sends are paused with
    the FX work (B716).
- Needs first: `engine2` (B494).
- Open: R2 and R3 after the critic (B357); the heavy-patch policy for the current engine, whose
  worst known patch is over budget today (B441 phase 3); one CPU measurement on the human's
  Windows PC, replacing the assumed ×1.5 slow-machine factor (ADR-209 item 10); whether to aim
  below 10.7 % from PF-10's readings, the lead's arithmetic putting four settings on a min-spec
  core at about 5 % (B608); C2a's target in Serum-ratio terms, 1.5x, 2x or 3x Serum 2, once
  candidate 1 lands and the 1.0 path is re-timed (ADR-392, ADR-396 A1); ADR-380's remaining
  decisions 5 to 13 (thresholds, listening set, aliasing ceiling, model routing, user-facing
  modes, scoped timers, contract freeze point, eval role split, agent rung); whether per-source
  taps and level sends are in 1.0, once measured (B716, paused).

**Blind-Spot Armor and security gates** (`armor`). Every risk-register row is a named gate in
`./verify` or a visible hole on the dashboard; correctness and security share one catalogue.
Includes the runtime safety nets (B430).
- Governing: B448, B446, B430, B454, B455, B457, B505, B507, B535, B569 to B571, B671 to B674,
  B679 to B682, B685, B686, B690 to B692, B717, B718. ADR-197, ADR-194, ADR-196, ADR-199,
  ADR-200, ADR-205 to ADR-207, ADR-209 to ADR-215, ADR-233, ADR-237, ADR-393, ADR-394, ADR-397,
  ADR-398, ADR-413, ADR-417, ADR-418.
- Status: **in progress**; the nightly now runs. Law since 2026-10-08; phase 1 (the retrofit)
  complete; phase 2 ruled (ADR-209: engine now, shell at birth, legacy frozen) and its Wave 1
  built; new armor work waits behind building (ADR-215 item 4).
  - From the 2026-11-10 audit (ADR-393): the nightly runs (B671); R1, R2, R3, R5, R6 and R11
    cite it, and the score stays 0 of 12 green, 12 partial, 0 hole (B680, 2026-11-13). The dearest
    soak pair ran green in 107.3 and 154.4 min of the Linux job's 180 (B682, ADR-397). `./verify
    fast` runs five slow gates concurrently and counts skips (B672); CI's sanitize job fails when
    an oracle not on the pinned not-built list stops building (B673); `roadmap_check` holds the
    row format (B674, ADR-394).
  - Ruled by the human 2026-11-14 (ADR-398) and still OPEN: a dated item per partial row (B685)
    and a sha256 ledger for the protected references (B686); placed by the lead under it, also
    OPEN, a stricter weakening counter (B690). Items 18 to 20 are PROPOSED to the human (B691).
    The weekly audit is paused until B683 to B690 close.
  - Since then: B714's stage 1 retired three tolerance entries, registered nine and
    restored Weir's -140 dB idle stop (ADR-413); RTSan over the shell's swap read 0 violations,
    its plants firing (B718, ADR-417); the initialised-but-silent host window is pinned as named
    open holes on the dashboard (ADR-418 A1). Slot meters to the contract are paused with the FX
    work (B717).
  - Earlier: the sanitizer loop reaching every executable (B454 item (1), ADR-205; items (2) to
    (7) left for the shell's build design), parallel CI sanitizers (B505), a scratch home for
    store oracles (B507), tolerance exclusions pinned (B570). B569, B571 and B692 are open. B535
    (the armor checks see `engine2/`) was built 2026-10-24 (PR #1208) but its row still reads
    OPEN, and B572 (OPEN) lists it among rows that read open but are merged.
- Needs first: nothing.
- Open: the machine account for agent PRs, then code-owner review (ADR-210); each wave's
  thresholds table (ADR-209 item 5), the fuzz's having waited for the nightly deep run, which has
  now run (ADR-213, B680); whether bit-identity pins count as goldens (phase 2 proposal,
  section 7); the audit's items 18 to 20 (B691); B692's time limits; what the Live check's
  session log shows of the initialised-but-silent window (ADR-418 A1).

**Conformance, distribution and legal** (`distrib`). What a release must clear outside the DSP:
pluginval, auval and clap-validator on the signed builds (B427), frozen identities diffed against
the last release (B428), the Windows host test before any Windows release (B447), signed
installers, licensing and the update path (B412), trademark and licence items (B433).
- Governing: B427, B428, B447, B412, B433, B432, B99, B471, B472, B474, B456, B719, B720.
  ADR-190, ADR-196, ADR-204, ADR-205, ADR-209, ADR-219, ADR-236, ADR-399, ADR-418.
- Status: **planned**; the ship-blocking rows from the B426 pass are still OPEN (B427 and
  B428 planned, B433 with the human and counsel). Platforms: macOS arm64 and Windows x64 (B432); Intel macOS is not a 1.0
  platform (ADR-209 item 8); B99(a)'s Windows residuals are open. AAX and a standalone app are
  out of 1.0 (ADR-190 A10, A11). The licence allow list is ratified (ADR-204, ADR-205); the
  direction is ruled: horde stays public, all rights reserved until 1.0, then the GPL (ADR-219,
  B471). The private pre-commercial legal reads of blade synthesis (B472) and the edge-correction
  options (B474) are DONE. For 1.0 a module's name clearance is B433's self-run screen, recorded
  privately (ADR-236 item 5).
  - Since 2026-11-05: ADR-399 costs one more permanent host id in every FX slot, in the synth and
    in the FX device (ruling 1), and Echo moves its time divisions to RC-7.4's table before its
    keys freeze (ruling 2, B428). pluginval 1.0.4 at strictness 10 found 230 state-restoration
    failures in the wrapped VST3 (ADR-418); horde now tells the host after every load, with a null
    guard patched into clap-wrapper's VST3, and the failures read 0 (B720). Two more patches carry
    the AU's saves, loads and edits while uninitialised (ADR-418 A1). All are built in B714 S2's
    stage A; the human's Live check on the AU and the VST3 is outstanding (B719).
- Needs first: `shell` (B427).
- Open: copy protection, signed installers and the update path (B412); the GPL's version and the
  copyright holder's formal name, settled when the licence file is written (ADR-219 item 3); the
  counsel items, trademark screening and licences (B433); whether to suggest the VST3 null-guard
  patch upstream to clap-wrapper, an outward act the lead asks before (ADR-418 ruling 7).

**GUI 3 and the screens** (`gui3`). The labs assembled into a new GUI that binds only to
generated manifest keys (B308 L2), played today on the clean-room engine in the test plug-in; FX
modules as software on screens, each module designing its own glass for the GUI session to
review; the settings page and file manager. The GUI never interferes with playing (B449);
accessibility at Surge XT's level (B432).
- Governing: B302, B449, B432, B271, B322, B336, B261, B308, B531, B532, B536, B544 to B546,
  B548, B549, B553, B555 to B558, B565, B578, B581 to B584, B586 to B589, B591, B593 to B596,
  B616, B617, B628, B631, B636, B656, B697, B699, B711, B712, B715, B717, B721, B723, B724.
  ADR-116, ADR-186, ADR-190, ADR-229, ADR-230, ADR-235, ADR-259, ADR-261, ADR-262, ADR-266,
  ADR-272, ADR-273, ADR-277, ADR-291, ADR-315, ADR-316, ADR-319, ADR-321 to ADR-323, ADR-329,
  ADR-333 to ADR-336, ADR-338, ADR-340, ADR-341, ADR-345, ADR-346, ADR-361, ADR-369, ADR-387,
  ADR-400, ADR-403, ADR-409, ADR-410, ADR-414, ADR-419, ADR-421. The GUI session's own records,
  now GUI-1 to GUI-77 and GB1 to GB43 (ADR-346), are cited in prose only.
- Status: **in progress** (B302, judged B677). It is one wired shell, built through the GUI
  session's chain of custody, ruling → design master → vendored bundle → shell → engine
  (ADR-316, ADR-336, ADR-346; B584, B595, B596); each GUI ruling states its engine impact, held by
  `tools/engine_needs_check.py` (ADR-361, B617), and the lead schedules those needs (B616).
  - **On the engine.** Since 2026-11-05 GUI 3 plays the clean-room engine in the test plug-in: the
    bridge and the page's plug-in mode merged and were installed (B628, judged DONE by B677;
    GUI-46), the page side's follow-ups in progress (GB26). Controls the engine can't act on stay
    dimmed and visible (GUI-46). The page drives the plug-in's morph, awaiting the human's ears
    (B636, GB34, GUI-59), and the FX page draws the test rows (B711 built, in PR; GUI-74, GB40).
  - **Ruled since 2026-11-05:** the morph's eight questions (GUI-51, B631); per-corner mappings
    (GUI-53, their GUI GB31, open); share bars in 1.0, built (GUI-56 A1, GB17); the oscillator
    layouts (GUI-57); envelopes (GUI-47); a mark per FX screen (GUI-58; bezel lamps, GB33). GUI-56's
    morph rail is replaced after 1.0 by a path modulator (ADR-403, B704). Only a switch or mode
    hides a row, on the FX glasses and on horde's own pages (GUI-77 and its A1, narrowing GUI-21).
    ADR-369 closed thirteen labs on 2026-11-05 and queued the page chrome lab (B555 to B557) and
    the Random lab (B578) for a real review.
  - **The wavetable** (ADR-387) brought new Osc-page looks, ruled in a lab: the frame stack and
    the viewer's mappable drags (GUI-62 to GUI-72; the wavetable page lab, GB37, still OPEN). The
    3 x 3 PM matrix lives in three places: an Osc dashboard card, a row on each Osc page and the
    signal flow, the card and row editing the same corner values (GUI-65; their looks closed by
    GUI-67). The signal flow lab is not started (GB38).
  - **FX on screens.** FX routing is one graph, a ladder beside a send matrix from sources
    through filters to Out (GUI-75, GUI-76; GB41, GB43), in the shell and labelled MOCK until the
    bridge publishes the wire model (B715); per-source feeds are measured first (ADR-414, B716).
    Each FX module designs its own glass and the GUI session reviews it (ADR-400, ADR-409, B712).
    horde taps each slot for scopes (ADR-419; B723 in progress, the build B724 queued after B714
    and B715). FX work is paused after B714 S2's stage A (ADR-421), stages B and C continuing at
    low priority (ADR-421 A1), with module mailboxes answered when replies are due.
  - Still binding: B449's R1–R11, B432, the readout snapshot RC-8 (ADR-229), the design system
    (ADR-259, ADR-262, ADR-266), the interaction specs (ADR-261). The settings lab (B261) carries
    no status yet (UNSTATED).
- Needs first: `shell`, `engine2`, `morph`, `rack`, `modulators`, `fxmorph`, `intent`, `modmorph`,
  `mix`, `maw`, `sluice`.
- Open: the GUI session's open questions live in its own rows (GB1 to GB43) and its design
  ledger, and this plan does not restate them. Beyond those: the phase carpet and scale-selector
  picks, and readout taps RC-8 does not carry (B531); the looks owed on B544, B545 and B549, which
  B677 judged DONE, unconfirmed, while their notes still read "awaiting the human's look"; engine
  sync, shared memory against mirror and confirm (B588); how morph and modulation show on each FX
  glass (B591 OPEN; GUI-58 ruled the marks, and each glass is reviewed against its own rules
  list, ADR-409, B712); bezel lamps, picked from a lab not yet started (GB33); confirming or
  overruling the scope tap's readings before B724 builds (ADR-419); whether per-source feeds and
  level sends are in 1.0, once B716 measures them (ADR-414); whether GUI-56's drawing modes and
  the puck scrub carry to the path modulator, the lead's reading and the GUI session's to rule
  (ADR-403); the wheel outside a screen and Option + wheel (GB6); the global signal flow's look,
  in a lab started when the human asks (GB38).

**Presets and the factory library** (`presets`). Global presets that cover everything the synth
can do, in three tiers (oscillator, corner, global) with corner auto-ingest; a Serum-like
wavetable library beside the patch library, seeded by the blade bake; every FX module's presets
roped in; the factory library re-voiced at the factory patch session.
- Governing: B395, B641, B709, B706, B728, B658, B645, B622, B261, B312, B349, B453, B130.
  ADR-186, ADR-167, ADR-197, ADR-202, ADR-169, ADR-226, ADR-231, ADR-251, ADR-282, ADR-294,
  ADR-352, ADR-373, ADR-376, ADR-382, ADR-387, ADR-388, ADR-395, ADR-406, ADR-415, ADR-421.
- Status: **in progress** (was planned), on raw material and the library only; the presets lab
  itself stays OPEN, later, after the functionality (B395).
  - **The blade bake.** The wavetable replaced blades for 1.0 (ADR-387): the bake runs once,
    offline, one cycle per member, and nothing blade-era loads (ADR-406, amending ADR-388; B658
    amended). B706's archive merged 2026-11-24 (#1516); the row stays in progress, its proof run
    on clean checkouts of the tags owed, and pushing the tags and publishing the release the
    human's. Bake-1, the transplant tap, is green on three presets; the
    rest of the 83 bank presets and the 16 demos (B645) is queued, most not all (B709 QUEUED,
    ADR-406 A1). S6c, the lead's stage that runs the bake (ADR-406), is heard at the wavetable's
    checkpoint 3 with S5b, S6 and S6b (ADR-421 ruling 7, B728).
  - **The wavetable library.** Lane 2 of the wavetable refocus is under way: S6b, the eight
    factory tables, then S6, the library, whose oscillator preset tier is one table with an ingest
    contract the lead writes (B728, ADR-421 ruling 5). The baked tables go to the library (ADR-406
    A1); custom wavetable file import is in 1.0, at S6 (ADR-421 A1 ruling 8); audio import is
    after 1.0, and 1.0's factory table set is formulas only (ADR-415 ruling 2).
  - **The tiers.** Before 1.0 every global preset is richer than one morph-less oscillator with
    no FX or modulation (ADR-382, B641, a 1.0 gate). Corner presets come from the patch's own
    corners and a user library shared by every patch; Save current sound stores what is heard; an
    asterisk marks every edited preset; a preset saves the puck (ADR-373, ADR-376; the GUI
    session's GUI-50 and GUI-51, and GUI-59 on the test plug-in).
  - **The bank.** It is re-voiced at the factory patch session after the synth is built, and only
    what that session keeps ships (ADR-387, ADR-406 ruling 3); B622 waits on it. The bank's K is
    stored raw: X23's rescale is removed (ADR-352 ruling 4), which leaves most of the bank for
    that session to re-voice. B257's order is superseded (ADR-395); B312 is judged DONE; the
    legacy shell's factory bank row B130 is still OPEN.
  - Still binding: the format writes `os` or a version (B395, ADR-197); module browsers over
    horde's store (ADR-202); macro home values (ADR-169 A5, B453); the modify law (ADR-251);
    module blobs and the note-processor format, in which Arp authors its own factory presets
    (ADR-294, ADR-282 item 4); loudness evened at the bank stage (ADR-231); velocity and
    aftertouch mapped by default (ADR-226 item 4).
- Needs first: `history`, `testing`, `engine2`, `wavetable`, `morph`, `gui3`, and every 1.0 FX
  module (`maw`, `sluice`, `reverb`, `echo`, `bulwark`, `eq`, `fxfilter`, `drive`).
- Open: how the three tiers are browsed, and whether one preset file can serve two (ADR-382,
  B641); which baked tables ship at 1.0 and in what storage form, at the factory patch session
  (ADR-406 ruling 3); what "everything that fits under corner rule" means for auto-ingest
  (B395); commissioning sound designers for the 150–400-preset norm (B395); the
  negative-coupling presets' starts, judged A/B in the preset round (ADR-226 item 13).

**User manual** (`manual`). The horde 1.0 manual in `docs/manual/`: one markdown chapter per
topic with a registry of every figure, table and audio example, plus an agent-facing operating
reference for dictating patches (`docs/manual/agent/`, B629); tutorials and a support channel
follow (B413).
- Governing: B451, B629, B413, B583, B582, B640. ADR-186, ADR-190, ADR-315, ADR-335, ADR-345,
  ADR-369, ADR-381, ADR-395.
- Status: **in progress**. The scaffold was built 2026-10-09 (#1009): 20 chapters, 244 sections
  and a 233-entry registry, held to this plan's part ids by `manual_scaffold_check`; writing the
  musician prose is not in B451's scope. Since 2026-11-05 an agent is drafting the agent-facing
  layer, so the human can dictate patches to an agent (B629, OPEN): a README, concepts citing
  SPEC-ENGINE rows, a parameters table generated from the GUI's params and PA-8, about 8 recipes
  from bank presets, the `horde-patch/1` format with `patch_check`, and `agent_manual_check` in
  `./verify fast`. Unison 1 to 9 changes the agent manual in spec round 63 (ADR-381, B640, OPEN).
  B629 left the musician prose and change hooks to B56, which ADR-395 has since superseded, as it
  did B103's evidence layer. Every control needs an anchor: right-click is to open a local manual
  page at it (ADR-315, B583, OPEN), and the same menu is to flip a mapping's polarity (ADR-369); a
  fixed hover box is to show each parameter's description (B582, ADR-335, ADR-345, OPEN). Bulwark's
  56-control manual page is source text for chapters 11 and 12 (B583). The registry's `engine`
  and `port` citations move to `engine2` at the next revision (B451).
- Needs first: `gui3` (its screenshots, B451); `engine2` (B629's concepts and parameters table).
- Open: whether the manual is in 1.0: "the manual is for 1.0", in `docs/manual/`, is the lead's
  default, open to the human (B451); tutorials and a support channel follow 1.0's feature freeze
  (B413). Which row now carries the musician prose and change hooks, B56 having been superseded
  (ADR-395); the records do not settle it.

## Order of work

**APPROVED 2026-10-27 (ADR-292 item 2, B331): B331's lab-sync order, S0 to S6, as the lead first
proposed it.** Track B below is that order, and B331 is still IN PROGRESS. Each module's scope list
freezes at its lab sync (ADR-190 A1); Shriek syncs in S4, at its turn (ADR-292 item 2).

**REFOCUSED 2026-11-30 (ADR-421, B728): the wavetable is the focus.** The human ruled that the
wavetable member replaces blades for 1.0, with three oscillators (ADR-387, B655), and then made
its build the focus, in three lanes with the human's sign-off at four checkpoint sessions. B331's
order is not changed. What changed is what runs now: a new step, A0, leads track A; the FX work
paused after B714 S2's stage A, and hosting new FX modules waits behind the wavetable (ruling 3),
while B714 S2's stages B and C continue at low priority (ADR-421 A1 ruling 9). The wavetable
build's stages, S0 to S8, are its own; they are not track B's S0 to S6.

Two orders, on purpose. The [parts table](#the-parts)'s edges are COMPLETION dependencies. The
stages below order the human's REVIEW sessions, and a lab can rule its laws before its
prerequisites are built. The FX algorithm morph, for example, ruled D1–D8 and built three lab
rounds long before the rack exists, and GUI 3 is built as one wired shell long before S5
(ADR-316, B584). The wavetable's own build runs ahead of both: its S7 wires it into today's
engine without waiting for the engine's modulation (ADR-421 rulings 2 and 6).

**The wavetable's lanes and checkpoints** (ADR-421, B728). Lane 1, the builder, runs S2 to S5b
back to back. Lane 2, a second builder, runs S6b (the eight factory tables and Basic shapes), then
S6 (the library). Lane 3, the lead, prepares each next stage's gates. Between checkpoints a stage
closes on its checks plus the lead's clean-copy `./verify`; instruction counts run at every stage,
and the timed runs and listening batches move to the checkpoints (ruling 1, amending ADR-385 and
ADR-380 A1).

| Checkpoint | Signed off | Where it stands |
|---|---|---|
| 1 | S2 and S3 | S0 closed 2026-11-24 (ADR-407, B705), S1 2026-11-29 (ADR-415 A1). S2 closed 2026-11-30 at 41.5 % of WT-BUDGET, re-read as "closed, independent check owed" (ADR-421 A1 ruling 10); that check clears S2 once faults F-1 to F-4 are fixed (ruling 16). NOW S3: lane 1 fixes F-1 to F-4 under the lead's gates, with a similarity gate and hidden sources (ADR-421 A2). After F-1's fix, the lead re-froze only the two tier-1 scenarios it moves (A2 ruling 25). The listening includes bright-table glides (A1 ruling 11). Whether the frame position steps or ramps between control ticks waits on the human's listening, and nothing is built either way until it is ruled (A1 ruling 14). |
| 2 | S4 and S5a | Lane 1, after S3. |
| 3 | S5b, S6, S6b, and S6c's listening | Lane 2 is under way on S6b. S6 builds custom wavetable file import, in 1.0 (A1 ruling 8); the preset tier is one table with no oscillator settings (ruling 5). S6c, the blade bake, is heard here (ruling 7): bake-1 is green on three presets, and the rest of the 83 bank presets and the 16 demos are QUEUED (B709). The lead's reading in ADR-421 (a): lane 2's stages build ahead and close here, with S5b. |
| 4 | S7 and S8, the plug-in in Live | S7 opens when S5b, INTEGRATION step 8 (S6 and S6b) and step 9 (the SPEC-ENGINE round) are done, without waiting for the engine's modulation (ruling 6). The modulation destinations land later as their own row (INTEGRATION step 11b; the lead's reading (b) in ADR-421). |

**Track A — the C++ spine** (agent-paced; runs alongside the lab sessions):

| Step | Work | Parts |
|---|---|---|
| A0 | **The wavetable oscillator, now the focus** (ADR-421, B728): the staged build above, with sync always on (ADR-389) and WT-BUDGET at 5 % of a core per oscillator (ADR-390), now at crossfade scheme (ii) (ADR-415 A1). C2a's target is ruled after the builder's candidate 1 and a re-time (ADR-396 A1, B670). TABLECASTER is not in 1.0 (ADR-421 ruling 4). | `wavetable`, `engine2`, `perf`, `testing`, `presets` |
| A1 | **The new engine** (ADR-223, B494): stages 1 to 8 accepted, at the bank stage (ADR-284). On 2026-11-06 the morph went to the builder ahead of the remaining CPU work (ADR-370, B631), reversing ADR-354's order; CPU is now fixed as the human finds it while playing, and the 10.7 % target stands (PF-1 at 92.21 % in PF-3's run on `be7105c`, ADR-366). NOW: the morph in the test plug-in (B636, IN PROGRESS). THEN: modulation, spec round 62 (B637), which has had no engine code since 2026-11-06; the wavetable does not wait for it (step A0). THEN: cutover on §10.6's conditions and the human's word (ADR-284, ADR-354); how §10.6 applies after ADR-387 is not restated in the records. Meanwhile the current engine plays in the preview (B458, ADR-215) and the new one in Live through the test plug-in (B624, with the human). | `engine2`, `testing`, `perf` |
| A2 | The shell skeleton (ADR-186 §5; B398, OPEN, planned): the new identity (`com.mindlathe.horde`, ADR-235 item 5), the manifest (spec §5.1) and its reserved contracts RC-1 to RC-11. Its work runs ahead in throwaway shells: the preview and the test plug-in, which now carries GUI 3 over a bridge (B628) and one generic module slot (B714, ADR-410). B714 S2's stage A took pluginval's state-restoration failures from 230 to 0 (B720), and RTSan of the swap read 0 violations (B718). Open on the seam: B586, B587, B588 and B702; B277 stands PROPOSED. Frozen identities (B428), the wrapper boundary (B429) and the GUI rules R1–R11 (B449) land with it. It hosts Arp (ADR-282). | `seams`, `shell` |
| A3 | History on the skeleton (B389, OPEN, high priority), its acceptance grown as each feature lands; the engine's side is RC-11 (ADR-229 A1); its scope is ruled (ADR-235 item 2, ADR-267 A1, ADR-277, ADR-319, ADR-357). A note processor's undo and branch rules stay open (B577). | `history` |
| A4 | The pitch seam: the engine provides the published pitch and never glides, bends or quantizes itself (RC-3, ADR-232). Now a bend and glide stand-in in the test plug-in (ADR-370, B632, OPEN). Then the lanes' laws (B397), B504's glide system (QUEUED), and the quantizer on every pitch route (ADR-290, B554). MTS-ESP is IN (B431); MPE through CLAP per-note expressions is IN and is a modulation source (ADR-371 MQ11); room for Tonality (B390). | `bend`, `quant`, `mts`, `mpe` |
| A5 | The gates 1.0 must pass: Blind-Spot Armor (ADR-197; phase 2 ruled, ADR-209; new armor work waits behind building, ADR-215 item 4), with the nightly running (B671, ADR-393) and B684 to B686 ruled and OPEN; the ship-blocking B427, B428 and B433; the Windows host test before any Windows release (B447); the GPL at 1.0 (ADR-219). The private pre-commercial legal reads are DONE (B472, B474). | `armor`, `distrib` |

**Track B — lab sync** (human-paced, one lab per review session; B331's order, approved by
ADR-292). A part B331 does not name is placed by this plan, and says so:

| Stage | Work (B331's, unless marked) | Parts |
|---|---|---|
| S0 | Triage. Done in substance (B407); the 2026-11-05 review closed thirteen labs (ADR-369). New: the blade engine joins the archive (ADR-387, ADR-406); pushing its tags and publishing the release are the human's, and the proof run on clean checkouts is owed (B706, IN PROGRESS). | `archived` |
| S1 | Engine: the SCALPEL interface, then the Sub workshop, then filters. **Done in substance but for filters.** The engine-audit and legacy-roundup labs were retired (ADR-369); B386 is DONE and B376 still reads OPEN. The SCALPEL interface became the new engine's ratified spec (ADR-223 to ADR-229), and for 1.0 the wavetable member replaces blades (ADR-387). The Sub and noise oscillator are ruled and built (ADR-255, ADR-268). Left: the filters. Weir's SVF 12 plays in the wavetable lab (B659) and in the test plug-in (B660); the two filters run in either order or in parallel, never in a loop (ADR-414 ruling 2). Per-source taps are measured first (B716, paused 2026-11-30), and the SPEC-ENGINE round (X13, RC-1) waits on that ruling. Also open: the spec's questions (§11.1, among them Q31). | `audit`, `engine2`, `sub`, `noise`, `filters` |
| S2 | Modulation and morph: the modulator lab, the mod matrix lab (B392), the morph editor (B424), then the patch model (B263, judged DONE). The morph's questions are ruled (ADR-373) and it is being built (B636, step A1). The modulator-morph workshop closed (B396, ADR-372). The modulation system is ruled (ADR-370, ADR-371, ADR-372, ADR-375, ADR-378, ADR-379) and drafted as spec round 62 (B637), not yet built. Placed here by this plan: the intent slots (ADR-192; their macros wait on the resolver and the rack, B527) and the Random lab, whose low end is ruled (ADR-374, B634) and whose next round waits (B578). | `modulators`, `modmatrix`, `modmorph`, `morph`, `patch`, `intent`, `random` |
| S3 | Routing and mix: the mixer and routing lab with the master strip and gain staging (B402, OPEN, planned; B438; ADR-230), then the adaptive make-up lab (B503, QUEUED). FX route by per-corner send levels (ADR-410); the GUI's one routing graph is MOCK until the bridge publishes real routing (B715). How GUI-76's one make-up at the master sits with ADR-230's make-up before the rack is not settled in the records. Placed here by this plan: stereo (B408), the MPE design (B388; MPE is a modulation source, ADR-371 MQ11) and Arp's hosting (B539); Arp's reply is due by the module cutoff (B703). | `mix`, `master`, `stereo`, `mpe`, `arps` |
| S4 | FX: the FX chain morph, the FX page and design, the modules, then the screen aesthetic and logos. Begun 2026-11-24 with Scape after the engine in the test plug-in (ADR-408, B710); Scape and Weir now sit on B714's generic slot, whose S1 is built (ADR-412, ADR-413). **PAUSED since 2026-11-30** behind the wavetable (ADR-421 ruling 3; held mail B730). Ruled meanwhile: FX morph per corner and live in patches (ADR-410), feedback behind a toggle with one engine input in 1.0 (ADR-411), state budgets (ADR-401), each module's own glass (ADR-400, ADR-409), dry and wet taps (ADR-419; B723 IN PROGRESS, B724 QUEUED) and the meter beside the tempo (ADR-420, B725 QUEUED). Kiln's EQ and Drive (B605, its row OPEN) and Mangle (B726) are GREEN; Echo's adapter is owed (B694). B597 and B598 (OPEN) are built at this stage. The Kuramoto chorus left 1.0 (ADR-313). | `fxmorph`, `rack`, `maw`, `sluice`, `reverb`, `echo`, `bulwark`, `eq`, `fxfilter`, `drive`, `ott`, `mangle` |
| S5 | Presentation, then GUI 3: settings, layout, compact and aesthetics consolidated. The settings lab (B261) still carries no status; B449's rules and B432's accessibility apply. Started early: GUI 3 is one wired shell built by the GUI session under its own chain of custody and counters (ADR-316, ADR-336, ADR-346), and since 2026-11-05 it plays the clean-room engine over the bridge (B628). The wavetable brought new Osc-page looks, ruled in a lab; the signal flow lab is not started. | `gui3` |
| S6 | Calibration and content: the listening pass, the random patch P4/P5, then presets last (B395, OPEN, later). New: the blade bake runs once, offline, into a Serum-like wavetable library (ADR-406 with A1; B709 QUEUED), heard at checkpoint 3; lane 2 builds the factory tables and the library (step A0). Before 1.0 every global preset must be richer than one morph-less oscillator (ADR-382, B641). The bank is re-voiced at the factory patch session after the synth is built (ADR-387, ADR-406 ruling 3). B312 is judged DONE and B257's order is superseded (ADR-395). Placed here by this plan: the Serum reference test (B381) and the manual (B451, with B629's agent-facing layer). | `testing`, `presets`, `manual` |
| 1.0 | The legacy tag v0.9-legacy is cut and published (done, B255); deleting legacy waits on the human moving their work (ADR-186 item 6). The module cutoff is Friday 2026-12-11 (B509, ADR-236); CPU never cuts a module, and leaving one out is the human's call only if its process drags. How ADR-421's FX pause meets the cutoff is not settled in the records. The route to 1.0 runs through the refocus, whose last checkpoint is the plug-in in Live. Then the stability line. | `freeze`, `release` |

Where horde stands: on track A, step A0 is the focus, at the wavetable's S3 (checkpoint 1), with
lane 2 under way on S6b; the engine's morph is being built in the test plug-in (B636), and
modulation is drafted but has no engine code (B637). On track B, S0 is done but for the blade
archive's proof run (B706), S1 is open only on the filters, S2's labs are ruled with the morph
building, S3's mixer lab is OPEN, planned (B402), S4 began on 2026-11-24 and is paused (ADR-421),
and S5's GUI 3 started early (ADR-316). The lead put horde at about S1–S2 on 2026-10-09 (B450's
response to Bulwark), and no record dates a later position. This placement is the lead's reading
of the rows above, open to overrule, not a record.

## Critical path to 1.0

The longest chain of completion prerequisites among the parts that are **in** for 1.0, computed by
the map from the table above. The map recomputes it on every load, and its self-check 5 proves that
no longer chain exists. As of this refresh, 12 parts (10 on 2026-11-05, unchanged since
2026-10-17; 12 on 2026-10-09). The map highlights (recomputed 2026-12-06 at main c934dea4):

`audit` → `engine2` → `seams` → `sub` → `mix` → `rack` → `sluice` → `fxmorph` → `gui3` →
`testing` → `presets` → `release`

What it says:
- **Two links changed since 2026-11-05.** `seams` now needs `engine2` (ADR-229: the new engine's
  side of the seam is its manifest and reserved contracts), so the new engine is on the path rather than
  tied with the seam gate. And `testing` now needs `gui3` (GUI 3's browser check, GUI-44), which
  puts `gui3` → `testing` where `history` stood. `history` is now one link short of the path: it
  needs `fxmorph`, and `presets` needs it (B389).
- **It is one of six tied chains of 12** (enumerated 2026-12-06 by a script over the refreshed
  nodes): the head is `audit` or `wavetable`, and the fourth link is `sub`, `noise` or `filters`.
  The map highlights only the first chain it finds.
- **The wavetable is at the head.** `engine2` needs `wavetable` because S7 and S8 wire the
  wavetable member into the engine's member seam (ADR-385 item 2, ADR-388 item 4, ADR-421
  rulings 1, 2 and 6). Since 2026-11-30 it is the focus (ADR-421, B728): S3 is in preparation, the builder fixing
  faults F-1 to F-4, and S7 and S8, the plug-in in Live, are checkpoint 4. S7 opens after S5b and INTEGRATION steps 8 and 9,
  without waiting for the engine's modulation. The audit, the other head, is `ruled`; its 19
  deferred rows are spec Q31, built as proposed until ruled (B376).
- **The engine and the seam.** The new engine is at the bank stage (ADR-284), building the morph
  into the test plug-in (ADR-370; B636, IN PROGRESS), with modulation (B637) after it and
  cutover on §10.6's conditions and the human's word (ADR-354). B277's readiness check stands
  PROPOSED, never dispatched; the seam's nearest open work is one parameter table (B586), PA-8's
  live-when table (B587) and shared memory against mirror and confirm (B588). The sub and the
  noise oscillator are built in the engine's stage 6 (ADR-268) and done at cutover. The filters'
  SPEC-ENGINE round (X13, RC-1) waits on the ruling on per-source taps and level sends, which
  are measured first (ADR-414; B716, paused 2026-11-30).
- **The middle of the path is paused.** `rack` and `fxmorph` wait behind the wavetable since
  2026-11-30 (ADR-421 ruling 3); B714 S2's stages B and C continue at low priority (ADR-421 A1
  ruling 9). The mixer lab (B402) is OPEN, and the routing views are MOCK until the bridge
  publishes the wire model (B715). The module cutoff is 2026-12-11 (ADR-236); how the pause meets
  it is not settled in the records.
- **Sluice is on it.** `fxmorph` needs ADR-188's structural class for Sluice patches, and
  `sluice` needs `rack` because its XY and library run in horde's slot (B510). Sluice's code enters
  horde only at Sluice V1 (Sluice D-096, recorded on B328), and the copy rule for its design
  source is decided then (B698, BLOCKED). That date is Sluice's, not horde's.
- **The tail is presentation and content.** GUI 3 plays the clean-room engine in the test plug-in
  (B628). Presets come last by the human's rule (B395, OPEN, later), and the bank is re-voiced at
  the factory patch session after the synth is built (ADR-387, ADR-406 ruling 3).
- **Four of its links are open to challenge**, and dropping any one shortens the path to 11:
  - `sub`, `noise` and `filters` → `mix` are inferences, drawn dashed (all three must go, since
    they tie).
  - `mix` → `rack` is an inference too, and it survived a cycle break. This refresh removed 11
    edges to break cycles, among them `rack` → `mix` (B715, after B714) and `engine2` →
    `wavetable` (S7 waits for the SPEC-ENGINE round). Keeping B715's direction instead would also
    give 11. That the inferred direction is the right one to keep is the lead's reading, open to
    overrule.
  - `seams` → `sub`, `noise` and `filters` cite B275, which now reads SUPERSEDED (ADR-395, B678);
    again all three must go to shorten the path.
  - `gui3` → `testing` rests on GUI-44 alone.
- Parts that are conditional, open, superseded, parked or after 1.0 (`ott`, `mangle`, `manual`;
  `engine`, `edges`, `port`; `archived`; `kchorus`, `fxdevice` and the rest of
  [Post-1.0](#post-10)) are left out of the computation.

## What 1.0 is

1.0 is **horde 2's first human-cut release tag: the stability line** (ADR-186 §5(f)). Before it,
laws, parameters and ranges change freely, and projects saved earlier may change sound. After it,
a sound-law change is selected by the state header's version, and parameter ids and normalized
ranges are locked by the lockfile.

**The roster froze on 2026-10-07** (ADR-190, with Amendments 1 and 2). Three dates, not one: the
roster locked at the freeze; each module's scope list freezes at its lab sync; the MUST rows of
the module 1.0 bar (B439) are judged at the module cutoff, **Friday 2026-12-11** (ADR-236), with
horde-side rows judged at hosting. A module that misses the cutoff ships after 1.0 (A1). CPU never
cuts a module; leaving one out of 1.0 is the human's call, made only if its process drags (ADR-236
item 3). Anything undecided at the freeze went after 1.0 by default (A2). Two rulings since change
what 1.0 holds and how it is reached: the wavetable member replaced the blades and the plugin
gained a third oscillator (ADR-387, 2026-11-08), and since 2026-11-30 the route to 1.0 runs through
the wavetable refocus, three lanes with sign-off at four checkpoints, with FX work and the hosting
of new FX modules paused after B714 S2's stage A (ADR-421, B728); B714 S2's stages B and C continue
at low priority behind the wavetable (ADR-421 A1 ruling 9), and the FX mailbox items are held
meanwhile (B730). How that pause meets the module cutoff is not settled in the records.

What ships in it, by ruling (ADR-190 unless noted):
- **Sources:** the new engine (ADR-223, B494): one instrument-wide voice per note (ADR-224 item 1),
  up to 64 voices, default 16 (ADR-225 item 13), holding **three oscillators, each a swarm whose
  members read wavetables** (ADR-387, B655). The wavetable member is the swarm's only waveform
  source; blade rows retire with their ids frozen, and SCALPEL is history. Its four corner tables
  blend across the morph (ADR-377 A3, ADR-385), sync is always on with a softness taper (ADR-389),
  PM runs any to any among the three oscillators with feedback (ADR-385 A1, B654), and each
  oscillator is held to WT-BUDGET, 5 % of a core (ADR-390, ADR-415 A1). Beside them: the new Sub
  as the workshop ruled it, a recorded exception to the freeze (B514, ADR-246 item 4, ADR-255);
  the plain noise oscillator (A6, ADR-255), whose sampler is reserved, not shipped (ADR-246, B515);
  the filters, their DSP built in Weir (ADR-307), the two in either order, never a loop (ADR-414
  ruling 2).
- **Tables:** the wavetable library (S6), the eight factory tables and Basic shapes (S6b), and
  custom wavetable file import, built in S6 (B728; ADR-421 ruling 4; ADR-421 A1 ruling 8). The
  blade bake runs once, offline, into the library; its tables are raw material for the factory
  patch session, and only what that session keeps ships (ADR-406, B709). TABLECASTER is not in
  1.0 (ADR-421 ruling 4), and audio import of recorded sounds comes after it (ADR-415 ruling 2).
- **FX:** Shriek; Sluice; Scape; ECHO, now the sibling Echo (ADR-249); Bulwark's compressor; EQ,
  the FX filter and a simplified drive module (A7, A8), now built in Kiln and Weir (ADR-313). FX
  morph per corner like the engine, live in patches (old patches load dry) and route by real send
  levels per corner, heard first in the test plug-in through one generic module slot (ADR-410,
  B714).
- **Master:** Bulwark's master limiter on the master strip (B438), a true-peak limiter at up to
  1.0 % (ADR-275), always in the output path unless the player turns it off (ADR-292 item 1).
- **Modulation and performance:** the modulators and envelopes, ORBITAL, the Kuramoto LFO and the
  2-D random among them (ADR-370, ADR-371), the mod matrix with per-corner mappings (ADR-371),
  modulator morph (B396, ADR-372), the macros with the intent bus (ADR-192), morph with stepped
  morph glide (A12), where Structural keys follow their quantum boundaries except the wavetable's
  corner tables (ADR-377 A3), and the FX algorithm morph (B394, ADR-410), MPE plus channel
  aftertouch (A4), the quantizer with Quantize on pitch routes (A5, ADR-290) and a simple
  arpeggiator from the sibling Arp (A5, ADR-264), with the per-source stream behaviour aiming for
  1.0 as a recorded freeze exception (ADR-270), MTS-ESP (B431), the bend laws and the glide system
  (B397, B504), and a basic Random page (ADR-312, B578). The modulation system has had no engine
  code since 2026-11-06; the wavetable's modulation destinations are added when it exists (ADR-421
  ruling 2).
- **Platform:** true stereo (A9), history and undo (B389), macOS arm64 and Windows x64 (B432;
  Intel macOS is out, ADR-209 item 8), accessibility at the approved level (B432), and work that
  survives sessions: a host save holds the sound itself (ADR-418).
- **Presets and GUI:** the presets and factory library (B395) in three tiers, the oscillator tier
  one table with no settings (ADR-382, ADR-421 ruling 5), the bank re-voiced at the factory patch
  session (ADR-387); and GUI 3 (B302).
- **The shell:** the horde 2 shell with its own identity, as CLAP, VST3 and AU (ADR-186 §3).
- **The licence:** 1.0 is released under the GPL; until then all rights are reserved (ADR-219).

**Conditional:** Bulwark's multiband mode with the ATM preset (B423), and Mangle (ADR-331, B592),
whose admission check is GREEN but which is not yet hosted (B726).
**Out:** see [Post-1.0](#post-10); the Kuramoto chorus left 1.0 on 2026-10-29 (ADR-313); AAX and a
standalone app (ADR-190 A10, A11); TABLECASTER (ADR-421 ruling 4).

The gates it passes:
- `./verify full` green, which now includes the Blind-Spot Armor gates (ADR-197);
- the new engine's truth standard: its ratified spec, its Layer-0 invariant suite (spec §10.1)
  and the human's ears on the bank (ADR-224 item 8); any other core keeps its ADR-187 status,
  parity-proven or demoted with goldens and a Layer-0 suite;
- the wavetable build's own gates: each stage closed by its checks and the lead's clean-copy
  `./verify`, instruction counts at every stage, and the human's sign-off at the four checkpoints,
  the last the plug-in in Live (ADR-385, ADR-421, B728);
- the module 1.0 bar on every module, judged at the cutoff (B439, ADR-190 A1);
- every global preset richer than one morph-less oscillator with no FX or modulation (ADR-382,
  B641);
- the conformance gates on the signed builds (B427), and the human's Windows host test before any
  Windows release (B447);
- work that survives sessions held by outcome tests on CLAP, AU and VST3, and the human's Live
  check of a save and a fresh reopen on the AU and the VST3 (B719);
- the 55 shell-linked tools re-earned as horde 2's acceptance list (B308 H5).

The readiness gate on every source (B275) is SUPERSEDED (ADR-395); work in it that is still wanted
would return as a new row citing it (ADR-395 item 2), and no such row has been filed.

Open for the human: whether the manual ships with 1.0 (B451); whether per-source taps and level
sends are in 1.0, ruled on B716's measurement, which is paused with the FX work (ADR-414 ruling 1);
whether B707's odd-harmonic Resonator mode is in 1.0, after its A/B; which baked tables ship, and in
what form (ADR-406 ruling 3); the swarm's CPU target per oscillator (ADR-392, ADR-396 A1, B670);
whether the wavetable's frame position steps or ramps between control ticks under Linear, held for
the human's listening with nothing built either way (ADR-421 A1 ruling 14); whether checkpoint 4's
cells and baked states run with host automation in place of the global LFOs and routes, or wait
for INTEGRATION step 11b, where the modulation destinations land (held by ADR-421); and the
commercial-synth gap review (B409).

## Post-1.0

| Part | Governing | Note |
|---|---|---|
| Tonality integration (`tonality`) | B390 | After 1.0 by ruling, but the seam room is required NOW: pitch as a seam input, not hard-coded 12-TET; modulation sources Tonality can feed later. |
| Microtuning (`microtuning`) | B390 | horde's own microtuning waits for Tonality. B431 narrows B390 so that only the MTS-ESP client comes forward; it is in 1.0 (`mts`). |
| Granular module (`granular`) | B393, B13, ADR-190 | Based on the granular sibling. Its intake (B13) is PARKED, gated on that sibling maturing, and comes in by the INTEGRATIONS.md route. |
| Kuramoto chorus (`kchorus`) | B401, B393, ADR-190, ADR-313 | Out of 1.0 since 2026-10-29 (was conditional, ADR-190 A3); the module and its lab are not started. |
| Sampler (`sampler`) | B327, B330, B515, ADR-190, ADR-246 | The noise oscillator plays samples, Serum-style: designed now, shipped after 1.0, its parameter ids, a source mode and a sample slot reserved in 1.0. The plain noise oscillator is in 1.0. |
| Complex arps, step sequencers, generators (`seqgen`) | B391, B539, B559, ADR-190 A5, ADR-264, ADR-293 | "More complex patterns, step seq and generators after 1.0." Owned by Arp. Two arps behind one shared chord stage are after 1.0 too (ADR-293; B559, PARKED as judged by B677); Arp's answer to the brief (seq 9) is not in the records. |
| Vintage-textures FX module (`vintage`) | B444, ADR-190 Am. 2 | Tape warp and VCR artifacts, as its own sibling project; postponed 2026-10-07, nothing started. |
| Standalone application (`standalone`) | B411, ADR-190 A11 | The first post-1.0 deliverable. |
| horde FX device (`fxdevice`) | B528, B697, B698, B713, B716, ADR-254, ADR-400, ADR-409, ADR-410, ADR-411, ADR-414, ADR-417, ADR-418, ADR-421 | The whole device fed by the DAW's audio, with a MIDI sidechain for notes, soon after 1.0; every ruling touching the rack, modulation sources, presets, host ids or screens states its FX-device consequence. It takes the instrument's module rules (ADR-409 to ADR-411) and, once built, its state and preset-load rules (ADR-417, ADR-418). Its input stays one summed signal (ADR-414, B716). It hosts Sluice through the same slot; how it builds Sluice's screens waits on the copy rule (ADR-400, B698, BLOCKED). Its own build waits with the FX work paused on 2026-11-30 (ADR-421). |

Also out of 1.0, and not parts of this graph: AAX (ADR-190 A10, B410), Windows on ARM, Linux and
AUv3 (B432); the MIDI sidechain that sets the scale (ADR-237 item 8); 'harmonics' and 'ratio' pitch
modes, with a key reserved (ADR-255 item 8); triggered switches and iterators (ADR-267 A2, B542,
PARKED). Since 2026-11-05, more has been placed after 1.0:
- **Wavetable.** Audio import, turning recorded sounds into tables (ADR-415 ruling 2, docs/PARKED.md
  24); import of wavetable files is in 1.0, in S6 (ADR-421 A1 ruling 8). TABLECASTER (ADR-421
  ruling 4, docs/PARKED.md 25). The revision of QS-4 for its blind phase on rich tones (B729).
- **Morph.** Setting sets, the slot rule and per-setting instances (ADR-377, B635). Parametric
  morphing of structure, alongside new sound engines (ADR-377, B635); the wavetable's corner tables
  are the one exception and blend in 1.0 (ADR-377 A3).
- **Modulation.** The path modulator, which replaces the morph rail and is specified now (ADR-403,
  B704; B133 superseded). Note-on randoms, the trigger timer and impulses, the silent spring, and
  the MIDI gate and trigger (ADR-371 MQ12). Waypoints and region locks on modulator settings
  (ADR-379 M6), and storing an in-between switch shape as its own pattern (ADR-379 A2). ORBITAL's
  edge cushion (ADR-375 A1 item 2).

True-peak detection on the master, out by ADR-195, is in: Bulwark built it and ADR-275 allows its
cost (A1 measured 0.55–0.60 % of a min-spec core).

## Parked

- **Archived engines** (`archived`): SPECTRA, STATION, CANTO and the swarmalator. They stay built
  and gated in the frozen legacy tree, and none is lifted (B330, DONE, judged B677; docs/PARKED.md
  19, 22, 23; ADR-182). Their own rows read PARKED (B36, B249, B44, B162) or DONE (B153, B154).
- **The blade engine** (SCALPEL, ADR-184) joined the archive on 2026-11-24. The wavetable member
  replaces blades for 1.0 (ADR-387, B655): SCALPEL's references stay protected history, and blade
  ids are frozen, never deleted. ADR-406 (amending ADR-388 #1 and #3) bakes the blade bank once,
  offline, over the 83 bank presets and the 16 demos; nothing blade-era loads, and the baked tables
  are raw material for the factory patch session, loaded into a wavetable library as in Serum (A1:
  most presets, not all). The bake is B709, QUEUED; bake-1 is green on three presets. The archive
  is B706, IN PROGRESS: docs/archive/BLADE-ENGINE.md, renders of the 83 presets, and the tag
  `blade-engine-final` cut on horde, the clean-room engine and its tests. Pushing the tags and
  publishing the release are the human's, and the proof run on clean checkouts is owed. The lead's
  reading, open to overrule: the blade code in the new engine stays through S8 as WT-19's oracle and
  leaves at the retirement round. Open for the human: which baked tables and presets the factory
  patch session keeps for 1.0, and in what storage form (ADR-406 ruling 3).
- **Tabled:** COOPERATOR (B14, deferred by the human 2026-08-05), reverse FM (B363, after 1.0 by
  the human's own framing), filter self-oscillation as an intentional option (B292), and
  TABLECASTER, the random wavetable generator (B653, ADR-386): ingested as a candidate, not in 1.0
  by ADR-421 ruling 4 (docs/PARKED.md 25), so the wavetable part's S6b builds only the eight factory
  tables and "Basic shapes". The lead's reading, open to overrule: B363 is framed on a blade
  modulating the base wave, so if it is reopened after 1.0 it needs restating for the wavetable
  member.
- **Labels left behind:** B6 is SUPERSEDED (ADR-395), but the SCALPEL lab's B368, B372 and B375
  still read OPEN.

## Superseded

Kept as parts, with their ids, because the manual cites `engine` and `port` and `edges` is
kept for the record; no part depends on them.
- **Composed engine** (`engine`): replaced by the new engine (`engine2`) under ADR-223, and for
  1.0 the wavetable member replaces blades, so SCALPEL becomes history (ADR-387, B655 DONE).
  The composed engine still plays in the playable preview until cutover, under ADR-187
  (ADR-223 item 6). Its open decisions moved on: envelope decision 1 to spec Q31 and ADR-226
  item 10, and ADR-189's D1–D3 defaults are superseded by the new engine's spec (ADR-237 item
  10). Its rows only gained status labels from B677's pass: B382 is OPEN and the rest DONE.
- **Clean C++ port** (`port`): replaced by the clean-room build from SPEC-ENGINE (ADR-223).
  h2/engine/ stays at parity (B385, OPEN) with its parity check in verify full (B405, DONE)
  until the new engine replaces it; the new engine's invariant suite takes over the deferred
  aliasing and zipper suites (B404, OPEN). B332 and B379 are SUPERSEDED. The spec counts 27
  files and about 14,370 lines to retire at cutover (B494). B406's two questions (the 600 s
  verify full budget, and whether the key-mismatch warning should fail) stand until then.
- **Edge correction** (`edges`): ruled option (d), a 32-tap minimum-phase table (ADR-222); its
  build on the composed engine parked (B491, ADR-223 item 5); carried into the new spec's ED
  rows (ED-1 to ED-6), built at BD-8 stage 4 of `engine2`. The lab closed on 2026-11-05
  (ADR-369, B383); B466's table-design findings stay with the lead.

## Open human decisions

One list, grouped by part, and the same set as the map's (each part's "open human decisions"). A
decision that several parts list is written once, with its parts named. The row is where the answer
is recorded. Renumbered in this refresh, against main `c934dea4`: cite the row, not the number,
because the numbers move. The GUI session's own questions (GB1 to GB43) and its design ledger stay
in its rows; only those a part lists are named here.

Removed in this refresh (their numbers in the 2026-11-05 list in brackets). The items that list
already marked DONE in place are gone: the order of work, ADR-189's defaults, the scale sidechain,
counter-based draws, the noise oscillator, the rack-input lamp, the module cutoff date, the AU code,
the freeze tag, history scope, the WebAssembly toolchain, screen styles, Shriek's three questions,
the Sluice library and the automated-parameter budget. Earlier removals are in the 2026-11-05
revision of this section. Answered or overtaken since:
- [9] **seams:** B275 is SUPERSEDED (ADR-395, B678); what is left is whether B277 comes back (item 83);
- [13] **note-on randoms:** after 1.0 (ADR-371 MQ12); B264 is SUPERSEDED (ADR-395);
- [16] **modulator morph:** the workshop closed (B396 DONE, ADR-372); per-point Quantum stays (item 36);
- [17] **morph editor:** B269 is judged DONE (B677), and round 61 ruled region locks (ADR-373);
- [21] **the legacy Sub:** B399 is SUPERSEDED, discharged by B514;
- [23] **filter tolerances:** B290 is SUPERSEDED (ADR-395);
- [25] **filter count and routing:** two filters, in either order or in parallel, never a loop
  (ADR-414 ruling 2); what is left is items 51 and 52;
- [29] **corner FX buses:** B258 is SUPERSEDED (ADR-395); FX route by per-corner send levels (ADR-410);
- [44] **aliasDb:** B350 is judged DONE (B677), and no part lists the re-ruling;
- [54] **the nightly:** installed and running (B671, ADR-393);
- [66] **2-D random source:** in 1.0, with Walk, Jump and Scatter and a no-glide setting (ADR-371
  MQ12, ADR-375); B540 still reads OPEN;
- [68] **FX device, per-source routing:** it does not arise for the device, which has no sources
  (ADR-414); the instrument's side is item 51;
- [76] **tables for held sounds (B609, IN PROGRESS):** no part lists it; the lead reads it as
  overtaken by the wavetable member (ADR-387), open to overrule;
- [82] **FX bypass:** off is true bypass, the same for every module; RS-4.8 is amended (ADR-411
  ruling 2);
- [84] **X, Y and mappings:** X and Y are host parameters, and mappings are per corner (ADR-373,
  ADR-371).

Narrowed and kept: [14] ORBITAL velocity (item 31); [31] the rack-slot contract, whose state budgets
are ruled at 4,096 B per corner and Sluice 12,288 B (ADR-401), leaving the click ceiling (item 63)
and the whole-state ceiling (item 41); [36] p and K (item 62); [52] bank coupling, now only the
negative-coupling starts (item 95); [58] counsel, whose pre-commercial legal reads are DONE (B472,
B474); [63] the page chrome lab, now GN-40's Exempt readings (item 38).

1. **Frame step or ramp** (`wavetable`, `release`): under Linear, whether the frame position steps
   or ramps between control ticks. "Listen first, ask again": stepping puts sidebands up to 12.5 dB
   over the note in that band under a 5 Hz LFO on a dark table; 17 blind pairs wait for the human,
   and nothing is built either way until it is ruled (ADR-421 A1 ruling 14, B728).
2. **Frame count** (`wavetable`): 16 (WT-1) until the human hears S2's blended sine-to-saw sweep,
   then ruled (ADR-415 ruling 1); the listening moves to the checkpoints (ADR-421 ruling 1).
3. **The four checkpoints** (`wavetable`, `engine2`): the human's sign-off on (1) S2 and S3, including
   bright-table glides (ADR-421 A1 ruling 11); (2) S4 and S5a; (3) S5b, S6, S6b and the blade bake's
   listening batch (ADR-421 ruling 7, B709); (4) S7 and S8, the plug-in in Live (B728).
4. **ADR-421's held questions** (`wavetable`; the ones that touch them are also on `engine2`,
   `modmatrix`, `morph` and `release`), each for the checkpoint where it matters: whether
   checkpoint 4's cells and the baked states run with host automation in place of the global LFOs
   and routes, or wait for INTEGRATION step 11b; whether "today's engine" leaves out rounds 63 and
   64, the shared switch pick among them; whether ingest is the same as G3's import (its in-1.0 half
   is settled, ADR-421 A1 ruling 8); decision 6's timing; who runs step 11b's night; whether S6
   builds WT-46's random slot empty; whether step 12 waits for 11b. The lead's readings (a) to (c)
   stand open to overrule, among them that checkpoint 4 passes without the modulation destinations.
5. **D2a, the loop default on tables** (`wavetable`): keep 0.3 with the output bounded, lower the
   default, or a per-table limit (ADR-390); no later ruling in the records.
6. **P-37 and P-38** (`wavetable`): WT-F18's scene, and what the frame-count scan refuses and
   excuses; the lead's proposals (ADR-415 A1).
7. **Osc 3's block** (`wavetable`): in 1.0 (ADR-387), with its address, `mix.osc3` and `osc3.on`
   fixed (ADR-388 item 4); its morph keys, modulation destinations and GUI pages wait for its spec
   round (ADR-385 A1; B658 QUEUED).
8. **Baked tables** (`archived`, `presets`): which baked blade tables and presets the factory patch
   session keeps for 1.0, and in what storage form (ADR-406 ruling 3).
9. **C2a's target** (`engine2`, `perf`): 1.5×, 2× or 3× Serum 2 per oscillator, or another, ruled
   once the builder's candidate 1 lands and the 1.0 table path is re-timed (ADR-392 item 4, ADR-396
   A1, B670); PF-2 is ruled again after S5b (ADR-388 item 2).
10. **The CPU evaluation framework** (`engine2`, `perf`): decisions 5 to 13 (thresholds, listening
    set, aliasing ceiling, model routing, user-facing modes, scoped timers, contract freeze point,
    eval role split, agent rung), still PROPOSED beyond what its A1 ruled (ADR-380).
11. **New engine, the spec's open items** (`engine2`): SPEC-ENGINE §11.1 and §11.2, each before the
    stage that needs it (B494); this refresh did not recount them against the later rounds.
12. **Engine audit** (`audit`): the 19 deferred rows, now spec Q31 (keep, lock or cut each, and
    envelope decision 1's default curves), ruled during the build; the rows are built as written until
    then (SPEC-ENGINE §11.1; B376).
13. **Deferred tests** (`audit`): B420's deferred tests (basin, onset scatter, per-member envelopes, …).
14. **The gaps B500 exposed** (`engine2`): where the oscillators return to the host rate, where
    IF-1's per-note volume and pan expressions act, and who receives IF-1's load readouts; ADR-232
    named only the lifecycle's consumer.
15. **Gate-relaxation ledger** (`engine2`): the test author's owed engine-free checks, each back to
    the human for a ruling or returned to judged (B520, ADR-288).
16. **The source slot** (`engine2`): when it is built, and whether a later engine may replace the
    swarm inside an oscillator (B615).
17. **The test plug-in in Live** (`engine2`): what the human hears (B624 (5)).
18. **Cutover** (`engine2`): §10.6's four conditions, then the human's word (ADR-284, ADR-354); the
    records do not settle how they apply after ADR-387.
19. **verify full runtime** (`port`): about 600 s; a budget or a split into staged gates (B406 item
    4). The current engine's gates run until cutover (ADR-223 item 6).
20. **Floor warning** (`port`): whether the key-mismatch warning should fail the gate (B406 item 5).
21. **Poly glide** (`bend`): STILL DEFERRED by the human ("happy to save poly glide for another
    day"): do the bank's 22 poly presets that store a glide time glide by default? B504 (QUEUED)
    holds it.
22. **Mono under an arp** (`bend`): how mono treats the teed `direct` notes (B599, after ADR-344).
23. **MPE** (`mpe`): its design (B388); which expressions reach the swarm and the blades is spec Q2, ruled during
    the build.
24. **The member channels' bend range** (`mpe`, `modulators`): B504's per-patch setting, the one
    item B633 still lists before the modulation spec reaches the clean room (ADR-371).
25. **Quantize on mixed routes** (`quant`): the lead reads any route's toggle as snapping the pitch,
    for the human with the lab (B554, ADR-290).
26. **Arp's face** (`arps`): GUI 3's Arp page starts from the Arp lab (GUI-11); the look is the
    human's on the GUI session's batch (GB2; B553, B558).
27. **Arp's pattern blend** (`arps`): go or no-go once horde's CPU pass and the morph are done and
    Arp's measured A/B is in (B610, ADR-357).
28. **Arp's seq 17** (`arps`): its readings and its group change; horde's answer is still owed (B610).
29. **Stepped lists that grow** (`arps`): automation values shift when a stepped list grows (IF-11);
    no ruling yet (B604).
30. **Hosted-module undo** (`arps`, `history`): undo and branch rules for hosted-module state, and
    enforcing Arp's append-only lists (B577).
31. **ORBITAL velocity** (`modulators`): whether B267 (OPEN) still stands now that ADR-379 fixes
    ORBITAL's 1.0 outputs at 34 sources; not settled in the records.
32. **Round 62's open items** (`modulators`): the lead's proposed defaults, among them the fine
    questions of ADR-375 and ADR-378 (B637).
33. **Onset scatter** (`modulators`): the recommendation (B370); where it lives is spec Q13.
34. **LFO delay and fade** (`modulators`): in 1.0 or not, linear or exponential, with destinations
    or not; or closed as covered by LF-13 and MS-17, as the lead recommends (B708).
35. **Unknown modulators** (`modulators`): X94, what a 1.0 build does with a later patch's unknown
    modulator, source or route (B704, SPEC-ENGINE §11.1).
36. **Per-point Quantum** (`modmorph`): whether it stands after hearing it, and ADR-349's open
    points (B601).
37. **Main's envelope map button** (`modulators`): GUI-47 ruling 3, whether it is the bank's map
    handle; the GUI session's reading, open to the human.
38. **Exempt readings** (`morph`): GN-40's three remaining readings (GUI-28) wait for the morph round
    (ADR-371 A1); the records do not say whether round 61 settled them.
39. **A Control route on the morph position** (`morph`, `modmatrix`): X93, MS-20 against MS-29 and
    IF-12 (ADR-403, B704, SPEC-ENGINE §11.1).
40. **The loop-mode control** (`morph`, `modmatrix`): where the per-patch control lives; GUI-53 leaves
    it unruled, and the GUI session proposes a place (GB31).
41. **The whole-state ceiling** (`patch`, `rack`, `arps`): 64 KiB is derived, not a measured host
    limit; ruled after B612's host save test, whose design goes to the human first (ADR-359 r2,
    ADR-411 Q19; B603). It includes the sum across corners and modules (ADR-401, B577).
42. **The table picker with morph off** (`morph`): whether it writes the audible corner's table
    (GUI-63's reading, open to the human).
43. **Morph sign-off in the plug-in** (`morph`): the human hears the morph on the lead's next build
    (GB34) and confirms no text highlight while dragging (GB36).
44. **Patch model** (`patch`): ratify it; B263's lab is judged DONE (B677), but no ruling ratifies it.
45. **The initialised-but-silent window** (`patch`, `shell`, `testing`, `armor`): the human's Live
    check of saves and reopens on the AU and the VST3 is owed (B719), then a ruling on what its
    session log shows of that window (ADR-418 A1 ruling 10).
46. **Device values on a browser preset or a paste** (`patch`, `shell`): whether they ask before
    applying, now that both count as host loads (ADR-418, the lead's reading put to the human).
47. **Preset tiers** (`patch`, `presets`): how the three tiers are browsed, and whether one file can
    serve two (ADR-382, B641), at the factory patch session.
48. **History page** (`history`): the human's look at, and merge of, the GUI session's built History
    page (GB3).
49. **Intent phrases** (`intent`): the phrase list for the named slots 5–8 (ADR-192; still missing
    per GUI-9).
50. **Intent spec** (`intent`): approve the SPEC-INTENT-BUS amendment for §3.1 and principle 2
    (ADR-192).
51. **Per-source taps and level sends** (`filters`, `mix`, `rack`, `engine2`, `perf`, `seams`,
    `gui3`): in 1.0 or after, ruled on B716's CPU measurement; B716 is paused with the FX work since
    2026-11-30 (ADR-421), and the SPEC-ENGINE round (X13, RC-1) waits on the ruling (ADR-414 ruling
    1, GUI-76 A1).
52. **Filters by ear** (`filters`): round 3's rulings: no filter type adding latency, R tracking's
    law, a comb zeroing its envelope amount, the routing matrix and a cost badge into the design
    system (B566).
53. **Weir's first types** (`filters`): which filter types sound most wrong and which Weir builds
    first (B567, Weir's Q-002).
54. **The odd Resonator mode** (`noise`): whether B707's odd-harmonic mode is in 1.0, after its A/B;
    whether it is a third setting of the Resonator switch or its own row, and which spec round
    carries it (B707, QUEUED).
55. **Make-up range** (`mix`): the make-up gain's range and the faders' laws (B402; ADR-230 A1 item 2).
56. **Adaptive make-up** (`mix`): whether it ships, after its lab's A/B (B503).
57. **The global signal flow** (`mix`, `gui3`): when its lab opens and which look it takes (GB38).
58. **True stereo** (`stereo`): which width candidates are in 1.0, and the mono-fold guarantee (B408;
    spec Q26).
59. **Weir's mix ramp** (`fxfilter`, `rack`): whether horde takes Weir's 5 ms per-sample ramp for
    `fxfilter.mix` in place of today's per-block, unsmoothed mix, and when; a settled mix stays
    bit-identical. Asked 2026-12-05, held while FX is paused (B730).
60. **Feedback** (`rack`, `fxmorph`, `mix`): the toggle's default and the 1.0 policy, by ear in the
    test plug-in (ADR-411 ruling 1, B714).
61. **FX slot picks under Quantum** (`rack`, `fxmorph`): each slot alone (the human's lean) or
    following the wire set's pick, after listening (ADR-411 ruling 3).
62. **FX algorithm morph** (`fxmorph`): whether ADR-193 D8's hand-tuning of p and K still applies,
    now that the lab rounds are closed (ADR-369) and ADR-410 moves topology changes to the quantum
    boundary; the records do not settle it.
63. **Slot-switch clicks** (`rack`, `reverb`): the click ceiling by ear in the first listening batch
    (ADR-218), A11 readings reported only until then; then whether Scape's worst reading (5.80 dB,
    Vintage to Clean) passes (B561).
64. **The scope tap** (`rack`, `shell`, `gui3`): confirm or overrule §12.12's P readings before B724
    builds it (ADR-419).
65. **The fixed-row ids** (`rack`): reconcile §12.5 with RS-5.6, and amend SPEC-MODULE-MACROS's base
    line, a protected path (B538, ADR-399 ruling 1).
66. **The RS-5.8 duplicate** (`rack`): the lead proposes ADR-332's row take the next free RS-5.x
    number (B695, PROPOSED).
67. **The note context's overflow rule** (`rack`): B530's rule for the capped note-event list, owed
    before its acceptance (ADR-257 A2).
68. **Echo's keyed fixed row** (`echo`): the lead's PROPOSED parts: the reserved id's name FX<n>
    Fixed Alt, the caps (two keys per map, one keyBy per module) and A1's extra refusals (B693, B694).
69. **A switch whose method depends on another key** (`seams`): the §12.7 form; Echo is asked
    first, then the form goes to the human (ADR-399).
70. **Shriek's FX-C** (`maw`): a fixed post-stage or a slot, still open in B318's text though the row
    reads DONE (the new engine builds a rack slot until spec Q23 is ruled), and B318's other items.
71. **Shriek's gate duck** (`maw`): on a hidden stepped key, the lead reads "skip it once the key is
    inert", open to overrule (B722 item 6).
72. **Shriek seq 55** (`maw`): take or decline the retired detail control and the amount default of
    0 when FX work resumes (B730).
73. **Bulwark Q7** (`bulwark`): whether "CPU never cuts a module" (ADR-236 item 3) bears on a
    CONDITIONAL mode's CPU slice; waiting on the human with Bulwark's bar result (B722 item 9).
74. **Module names** (`eq`): picked by the human from the FX-screens workshop (ADR-237 item 12, B336).
75. **Sluice's copy rule** (`sluice`, `fxdevice`): whether and how horde copies Sluice's design
    source, decided with Sluice's code entering horde under Sluice D-094; it decides how the FX
    device, the public clone and CI build Sluice's screens (ADR-400 ruling 2, B698 BLOCKED).
76. **Sluice in the slot** (`sluice`): how "a little harder to find" its XY and library are, when the
    slot UI is designed; the human's lean is not hidden (ADR-236 item 7, B510).
77. **Sluice tails** (`sluice`): label, stand-in gate, or leave (B369, OPEN, though its lab is
    retired, ADR-369); ADR-193 D5 plans a per-module tail cap.
78. **Mangle** (`mangle`): hosted by the cutoff (2026-12-11) or moved after 1.0 (B592); hosting is
    paused (ADR-421 ruling 3).
79. **A module left out** (`release`): whether any module is left out of 1.0 if its process drags
    (ADR-236 item 3), with hosting paused behind the wavetable (ADR-421 ruling 3).
80. **FX screens** (`gui3`): how morph and modulation show on each FX glass; GUI-58 ruled the marks,
    and each module designs its glass for the GUI session's review against a rules list (B591,
    ADR-409, B712). The bezel lamps are picked from a lab not yet started (GB33).
81. **Spec** (`shell`): which spec the rest of horde 2 (the shell, the rack, GUI 3) answers to
    (B308 M2); the engine's is `specs/SPEC-ENGINE.md` (ADR-224 item 8).
82. **Shell acceptance** (`shell`): ratify the drafted list with B398 (ADR-209, package P17).
83. **The readiness gate** (`seams`): whether B277, which waited on B275's superseded decisions,
    comes back as a horde 2 row (ADR-395 item 2; B308 M2).
84. **One parameter table** (`seams`): rule on the drafted rows for the LFOs, the matrix and the
    device settings (ADR-330, B586).
85. **Engine sync** (`seams`, `gui3`): shared memory against mirror and confirm, once B588's
    proposal is written (ADR-319 item 3).
86. **Armor** (`armor`): create the machine account, then switch on code-owner review (ADR-210);
    ratify each wave's thresholds table (ADR-209 item 5; the fuzz's waited for the nightly deep run's
    first run, ADR-213, which has now run, B680); whether bit-identity pins count as goldens (the phase 2 proposal, section 7);
    the audit's items 18 to 20 (B691, PROPOSED).
87. **Lab gates under load** (`armor`, `testing`): scale their fixed time limits, raise them, change
    verify's concurrency, or rerun when quiet (B692).
88. **ACCEPTANCE text** (`testing`): sanction the lead's draft for line 3 and L0-18 (B689).
89. **Serum 2** (`testing`): B381's stage 2, through the offline AU host: the human's review and
    presence at the first Serum load, `--preset` or parameter ids, the reference renders and the
    stage-4 engine choice (B381); Serum 2's CPU is already measured (ADR-391 A2, ADR-392).
90. **CPU** (`perf`): R2 and R3 after the critic (B357); the current engine's heavy-patch policy,
    its worst known patch over budget today (B441 phase 3); one measurement on the human's Windows
    PC in place of the assumed ×1.5 (ADR-209 item 10); whether to aim below 10.7 % from PF-10's
    readings, the lead's arithmetic putting four settings on a min-spec core at about 5 % (B608).
91. **Commercial model** (`distrib`): copy protection, signed installers and the update path (B412);
    the GPL's version and the copyright holder's formal name, when the licence file is written
    (ADR-219 item 3).
92. **Counsel** (`distrib`): trademark screening and licences (B433).
93. **clap-wrapper's null guard** (`distrib`): whether to suggest the VST3 null-guard patch upstream,
    an outward act the lead asks before (ADR-418 ruling 7).
94. **Manual** (`manual`): confirm the lead's defaults, among them "the manual is for horde 1.0"
    (B451); and which row now carries the musician prose and change hooks, B629 having left them to
    B56, which ADR-395 superseded.
95. **Presets** (`presets`): what "everything that fits under corner rule" means for auto-ingest,
    and whether to commission sound designers for the 150–400-preset norm (B395); the
    negative-coupling presets' starts, A/B in the preset round (ADR-226 item 13).
96. **Design-system looks** (`gui3`): the phase carpet and scale-selector picks, and the readout taps
    RC-8 does not carry (B531); the looks owed on B544, B545 and B549, judged DONE by B677 though
    their notes still await the human's look.
97. **GUI 3's open asks** (`gui3`, `modmorph`, `random`): whether the wheel also scrolls the page from
    outside a screen, and whether Option + wheel stays (GB6); the morphable-LFO and Randomize panel
    mock-ups (GB21, GUI-38).
98. **The Random tuning session** (`random`): the simplicity prior's shape and the chaos curve's low
    end, the chaos threshold's value, which settings random never touches, and output safety on
    extreme draws (B578, ADR-342, ADR-374 rule 6); the envelope-selector stand-ins: where moderate
    chaos ends, the cap on the chance, and `prior.envOne`'s 0.8 (GUI-55 A1, A2); whether ENV 4's
    tight decay means zero sustain (GB32).
99. **Random's readings** (`random`): the GUI session's readings of GUI-55, which the lead confirmed
    (noise and an off blade left untouched, noise never the only source), and its reading of ADR-374
    A2 ("osc 1's envelope" is whichever envelope osc 1 holds after the same draw), open to the human.

After 1.0, kept so they are not lost:

100. **The FX device** (`fxdevice`): the stand-ins for voice-bound sources (MIDI sidechain, an
     envelope follower), the AU type `aumf`, the preset rule for loading an instrument preset's FX
     chain, and the screen (B528).
101. **Two arps** (`seqgen`): on Arp's answer to brief seq 9, the stream tag's form, the selector's
     appended values and the face (B559, PARKED; ADR-293).
102. **The path modulator** (`modulators`, `gui3`): X95 to X100, before E.10 is built (B704,
     PARKED); and whether GUI-56's three drawing modes and the puck scrub carry to it, the lead's
     reading, the GUI session's to rule (ADR-403).
103. **QS-4's revision** (`testing`, `engine2`): one that keeps every ratified case and its must-fire
     tones, for the human's ratification (B729, PARKED; ADR-421 A1 ruling 17).

## Inconsistencies found

Flagged for the lead, not resolved here. Each carries its state: **RESOLVED** (fixed in the
records), **TRACKED** (owned by a row, not yet done) or **OPEN** (no row owns it). Items keep the
numbers they were first given, because rows cite them ("H2-PLAN inconsistency 26"); resolved
items are dropped, and their text is in this plan's git history. This refresh (2026-12-06)
re-checked every item still listed on 2026-11-05 against main `c934dea4` and adds items 43–50.
Found resolved on this re-check and dropped: 9 (B263 reads DONE, judged by B677), 17 (B452 reads
DONE, discharged by B514), 22 (B331 now notes that its title's trigger, the SCALPEL C++ port, is
superseded by ADR-223) and 41 (B674 gave every row three cells, B609 and B611 to B623 among them).

4. **TRACKED under B403 (OPEN), narrowed.** The charter's §Domain now opens on one unified engine
   whose members read wavetables (ADR-387) and calls the older family history unless a row says
   otherwise. It still names MAW, renamed Shriek (B433), and still calls SCALPEL's integration
   shape "the open question", though ADR-387 replaced blades for 1.0.
5. **TRACKED under B403.** B302 (IN PROGRESS, judged by B677) still frames GUI 3 as a switch-over
   from gui2, which belongs to the frozen legacy shell, while GUI 3 now plays the clean-room engine
   in the test plug-in.
6. **TRACKED under B403, narrowed.** B278, B288 and B289 are now SUPERSEDED (B678, ADR-395). B277
   and B282 still read PROPOSED and are not re-scoped per ADR-186; B277 also predates the new
   engine's manifest (SPEC-ENGINE §5.1).
8. **OPEN, narrowed (with what is left of item 24).** The freeze is done: v0.9-legacy was cut on
   2026-10-17 at the human's instruction. B308 (OPEN, judged by B677) still says "H5's corpus and
   H1's tag come before the freeze", and its M2 still asks which protected spec horde 2 answers to,
   with no note of ADR-224 item 8. The row needs a note of what the cut settled and what it still
   owes.
26. **OPEN.** B399 now reads SUPERSEDED (judged by B677), yet its own note says it still owes its
    first question, what the human dislikes in the legacy Sub, never asked as such. Either the
    question moves to a live row or the note says it is dropped.
27. **OPEN.** `specs/ACCEPTANCE.md` L0-13's "master peak ≤ 1.0 post-tanh" does not bind the new
    engine (ADR-226 item 8: "to be scoped with the human's sanction, as L0-1 was"). L0-1 carries
    its ADR-224 scope note; L0-13 still carries none (re-read at `c934dea4`).
28. **OPEN, widened.** `specs/SPEC-ENGINE.md` is the new engine's ratified contract (B494, ADR-224
    item 8), and ADR-230 item 5 treats an edit as "a change to a ratified spec, sanctioned by this
    ruling", but the charter's protected-paths list does not name it. `specs/SPEC-WAVETABLE.md`,
    whose WT-16 and WT-F19 were reworded by ruling (ADR-421 A1 ruling 15), is not named either.
    Whether either is a protected path is the human's call.
29. **TRACKED under B451.** `docs/manual/figures.json` still cites the superseded `engine` (33
    entries) and `port` (19), and `engine2` and `wavetable` none (re-counted at `c934dea4`). B451
    (IN PROGRESS) moves them to `engine2` at the manual's next revision.
37. **OPEN, not an error.** DECISIONS.md is append-only, so rulings sit in the order they were
    written, not by number. ADR-289 follows ADR-294 (held for spec round 42), and since 2026-11-05
    ADR-381 follows ADR-382, ADR-387 follows ADR-388, ADR-418 and ADR-415 follow ADR-420, and
    ADR-414, ADR-416 and ADR-417 follow ADR-421. A reader scanning by number will find these out of place.
40. **OPEN.** The map reads `ADR-n` headings and `Bn` rows only. Since ADR-346 the GUI session
    numbers its rulings `GUI-n` and its rows `GB-n`, so neither can be cited in a part's lists: a
    `GUI-n` there fails check 1, and a `GB-n` shows as missing from ROADMAP.md. This refresh again
    took them out of the parts' lists and cited them in prose: 200 citations across 32 parts (82 in
    `gui3`, 4 in `wavetable`: GUI-65, GUI-67, GB37, GB38). Teaching the page's parsers both forms is
    a change to its code, outside a refresh. No gate in `./verify` runs the map's five checks.
42. **TRACKED under B575 (OPEN).** H2-PLAN's `filters` and `fxfilter` follow ADR-307. B575's other
    files (the filter lab, the cost bench, the fidelity check, the lab index, `./verify`'s note)
    are not this plan's, and the row stays open for them.
43. **RESOLVED (this refresh).** The gap check found eleven things the parts' notes missed, now
    carried: the `wavetable` part itself, absent from the checked set; the 3 × 3 PM matrix (B654;
    GUI-65 and GUI-67 for its card and row) and ADR-421 A1 rulings 13 to 15 on `wavetable`; ADR-421
    ruling 7 (the bake's listening, heard at checkpoint 3) on `presets`; ADR-415 and its A1 (the
    frame count, WT-9 first, the 5.3 ms fades); B662's status, QUEUED (judged by B677), and the GN
    items it queues; B585 and ADR-369 on `morph`; B133, which no part listed, now in `morph`'s rows
    as SUPERSEDED by B704; B576's controls half, still OPEN, on `testing`; ADR-393's rulings 1 and
    2; and B535's status on `armor`. B704 itself is folded into `modulators`, beside the other
    after-1.0 modulator items.
44. **RESOLVED (this refresh).** Of the order verifier's 18 findings, 16 corrected or added to the
    drafted order of work before it was written, among them: ADR-385's "every stage" gates stated
    without ADR-421 ruling 1; the F-1 re-freeze credited to the builder's fix, where ADR-421 A2
    ruling 25 has the lead re-freeze; B719 named where ADR-421 A1 ruling 9 means B714 S2's stages B
    and C; ruled items stated as built (B723, B724, B725, B597, B598); B706's archive stated as
    finished; B709 stated as three presets done, where bake-1 is green on three and the row is
    QUEUED; "CPU pass first" quoted as ADR-354's where it is ADR-347's; and two step titles
    implying an order the records do not give (modulation before the wavetable, MTS-ESP and MPE on
    the pitch system).
45. **OPEN (the lead's reading, open to overrule).** The records give eleven prerequisites that
    the map cannot draw, because each closes a cycle with prerequisites it keeps. Left out:
    `wavetable` needs `engine2`, `modulators`, `modmatrix` and `gui3`; `seams` and `shell` need
    `rack` (B714); `morph` needs `modmatrix` (ADR-371 MQ17, ADR-372); `rack` needs `patch` (ADR-410
    ruling 2); `mix` needs `rack` (B715); `filters` needs `rack` (B716); `bend` needs `arps`
    (ADR-344). Both directions are real: S7 wires the wavetable into the engine's member seam and
    waits for the SPEC-ENGINE round (ADR-421 ruling 6), while the engine's 1.0 waits for the
    wavetable (ADR-387). As drawn, `wavetable` shows no prerequisite. Which direction the map keeps
    is the lead's reading.
46. **TRACKED under B572 (the lead's reading, open to overrule).** Rows whose status cell is not
    true to their own text: B376 reads OPEN, though its lab was retired at the 2026-11-05 review,
    superseded by ADR-224; B535 reads OPEN, though built 2026-10-24 (#1208); B605 reads OPEN, though
    Kiln's EQ and Drive are GREEN by it; B700 and B701 read OPEN, though built; B648 reads IN
    PROGRESS, though ADR-390 cites its 2026-11-09 timed run; B544, B545 and B549 read DONE (judged
    by B677), though their notes still await the human's look. B572's acceptance asks for true
    statuses.
47. **TRACKED under B403.** B674 (DONE) set out to resolve the duplicate ids B147 and B155, but
    ROADMAP.md still holds two copies of each, with different text, and `design_chain_check` pins
    the count at two, so `roadmap_check` passes. B403 still lists merging them.
48. **OPEN.** GUI-76 ruling 5 puts "one make-up gain, at the master", and its ruling 4 ends RACK IN
    as the one funnel into the rack. ADR-230 item 1 and its A1 put the make-up, a user control,
    between the engine's output and the rack's first slot, moving IF-6's restoring of loudness away
    from the master stage. No record reconciles the two; it bears on B402 and the master strip.
49. **OPEN.** The records are silent where a later ruling moved the ground: how SPEC-ENGINE
    §10.6's four cutover conditions apply after ADR-387; whether ADR-421's pause on FX covers Arp,
    whose reply is due by the module cutoff, 2026-12-11 (B703); and which row carries the manual's
    musician prose and change hooks, which B629 left to B56, since superseded by ADR-395.
50. **OPEN.** B331 (IN PROGRESS) still names the SCALPEL interface as S1's first step and carries
    no note of ADR-387, which replaced blades with the wavetable member for 1.0. The order of work
    places the wavetable at step A0.

## Keeping this true

- The lead updates this file when a ruling changes a part's status, rows or prerequisites, and
  updates the `DATA` block in `docs/design/h2-plan-map.html` in the same change. The map's
  self-check 4 fails if the two disagree. It reads only the parts table between the
  `parts-table` markers and compares ids, statuses, rows and prerequisites.
- The parts table cites rows as `Bn` only, and the map's `DATA` cites rows as `Bn` and rulings
  as `ADR-n` only. The map's parsers read only `| Bn |` rows in ROADMAP.md and `## ADR-n`
  headings in DECISIONS.md, so a GUI-n in a part's ADR list fails check 1, and a GB-n among its
  rows shows as missing. The GUI session's rulings and rows, on their own counters since ADR-346, are
  cited in prose and in a part's notes.
- After either file changes, run the map's self-check served (`python3 tools/serve_labs.py`,
  then `?check=1` or the button). It runs five checks, each with a must-fail control that must go
  red: every part cites at least one row that exists and every ADR it cites exists; the graph has no cycle;
  every edge names a real part and every status is in the vocabulary; the map agrees with the
  parts table; and the critical path is a chain of real edges ending at `release`, with no longer
  chain among the 1.0 parts. Checks 1 and 4 read ROADMAP.md, DECISIONS.md and this file over
  HTTP; opened as a file, they report SKIP, never a pass. No gate in `./verify` runs the five
  checks; `lab_load_check` only loads the page.
- A part id is renamed or retired only together with `docs/manual/figures.json`;
  `manual_scaffold_check` fails otherwise. A part that is replaced is marked **superseded** and
  keeps its id until the manual stops citing it.
- The map reads row titles and statuses live from ROADMAP.md. A part's status here is this plan's
  summary of those rows. When they move, the "Last verified" line above is what dates this
  summary.
- B683 (OPEN, ADR-398) moves closed rows out of ROADMAP.md into `docs/roadmap-archive/` and
  splits DECISIONS.md by hundred with an index, and every tool it lists reads the archive too.
  The map is not on that list. The lead's reading, open to overrule: B683's PR should teach the
  map to read the archive as well, or check 1 will report every cited closed row as absent, fail
  any part whose cited rows are all closed, and fail any cited ADR whose heading leaves
  DECISIONS.md.
