# 2026-12-10: modulation sources and modulator settings checked on ingest (ADR-429 M1, B742)

**What changed.**
- New `tools/modsource_contract_check.py`, wired in `./verify fast` right after `param_contract_check`:
  - It holds MS-8's source table (SPEC-ENGINE E.1) and E.5 to E.8's settings tables to 13 BLOCK rules, each with its
    own tag. There are 39 spec plants, every one asserting its own tag and its own message. Six more controls cover
    the must-read-zero cases, the delivery comparison and the lab count. That makes 45 controls, and the real spec
    reads zero.
  - The rules: src-structure, src-ids, src-scope, src-polarity, src-path, src-lists, src-default-route, dest-morph,
    dest-scope, mod-structure, mod-class, mod-continuity and mod-host.
  - It reuses `gen_gui3_controls` (cells, section, d2_rows) and `param_contract_check` (read_rows, sources_of,
    clause_keys, cleanroom). There is no second section-5 parser.
  - Two REPORT legs:
    - src-delivery compares against the clean room's spec copy and prints a HOLE when the clone is absent or
      unreadable;
    - lab-morph counts the wavetable lab's routes to the morph position, which are B737's to remove.
  - The human's two open questions print as NOTE lines. Spec defects print as FINDING lines. Neither sets the exit
    code.
- `docs/standards/MODULARITY.md` §2: HOLE → ENFORCED, naming the check. Its field list is corrected per the
  design's modularity_md_fixes. "Rate" now reads as MS-41's path rule, scope as MS-8's `global`/`per-note`, and range
  as the new-route polarity. Membership in MS-8 is the routable flag. The citations are now MS-8, MS-10, MS-12,
  MS-27, MS-29, MS-40 and MS-41. mod_check and measure_modsources are named for what they are: the legacy oracle
  and unwired timing.
- `docs/standards/README.md`: the MODULARITY row now says sections 1 and 2 are enforced.
- ROADMAP B742 (the lead's row): the same corrections, and marked DONE with evidence.
- No gate weakened; one check added and wired (ADR-180 §1). DECISIONS.md untouched: no new ruling.

**Why.** ADR-429 M1, the human's request of 2026-12-08: "every new parameter plays well with the mod matrix and the
morph, and that should be enforced automatically and deterministically upon ingest". The poll extended it to
modulation sources. B742's acceptance: §2 turns from HOLE to ENFORCED, naming its check.

**Evidence consulted.**
- The design and its one review round (`b742-design.json` in the lead's scratchpad; TEST-STANDARD §4 item 3 and
  ADR-215 item 5: one round for test tooling, so no further critic pass).
- The recheck's four must-fix items, all applied:
  1. mod-continuity's grammar is written out against the real M range cells: '0 to 1 each', '0 to 360°', '−1 to 1',
     'pads per s', 'pow'. PM-6 is dropped as a basis.
  2. ORBITAL's range reads as a product (MB-9's 34 = 4×6 + 4×2 + 2).
  3. dest-morph rests on MS-27 (one key space) and IF-11 (one host table) for every class, and on MS-12 (b) for M
     rows (option (a)).
  4. No extra critic pass.
- The recheck's should-fix items, applied:
  - the per-body exclusion matches the whole row;
  - a `host` mark in E.6 to E.8 that MS-40 does not name is refused (mod-host);
  - lab-morph counts presets and the 2-D random's map too, and its positive control is a planted entry;
  - "no `| source id |` table outside E.1 but PM-8's" is a red rule;
  - dest-scope's phrase starts at '(a) an engine key', and the heading map is closed;
  - src-ids rests on MS-13, MS-16 and MS-36, not PM-14;
  - LocateError prints a HOLE in src-delivery.
- The recheck's answerable questions are taken as the lead's readings and cited in the check's header.
- SPEC-ENGINE was read by headings and row ids at origin/main 51d2cb92, after ADR-425 R2's amendments. Every
  fixed phrase was confirmed present exactly once. Every plant anchor is asserted unique, which caught one plant
  that first hit X21 instead of MS-11.
- cleanroom-tests origin/main d176328 (2026-12-06): src-delivery reads 0 differences over 186 entries (72 source ids,
  114 settings keys).

**TRIAGE.**
- TRIAGE B742: normal × moderate → BLOCK. A source or setting outside the contract is a dead or wrong route or
  control in ordinary use. Evidence: section 1's precedent, and the 39 plants.
- TRIAGE B742-delivery: normal × minor → REPORT. The clean room is the test author's (ADR-247).
- TRIAGE B742-lab: normal × moderate → REPORT. B737 owns the fix and its refusal plant. Today it reads 14: 2 DESTS
  entries, 11 preset routes and 1 map.

**FINDING (spec items for the lead; specs/ is read only here, and each line is derived each run, so it clears when
the spec is amended).**
- MS-8's `orb.b1.x` … `orb.b4.accel` ends on `accel`, not the list's last observable `angle`. Read as a product by
  MB-9's count. A spec tidy would write `orb.b4.angle`.
- MS-8's `lfo1` … `lfo4` take their scope from `lfoN.voice`, an S corner key, so the scope can flip with the morph
  (MO-13). MS-46 and MS-47 do not say what a mid-play flip from Global to Per note does under Refuse.
- MS-38: engine sources have nothing to follow without MIDI, yet the device has no engine. Whether `oscN.*` exist
  on the FX device is unstated. FX is paused (ADR-421).

**Open for the human (NOTE lines, never red, not decided here).**
1. How the macros, X and Y are named as route sources. MS-10 makes them sources and MS-8 has no row for them. A
   route's identity is (source, destination) (MS-13, MS-16), and routes are saved (MS-36).
2. The key names of ORBITAL's per-body settings (mass, pinned, instant mass), and whether home and initial velocity
   are keys or preset data (E.7, MB-10). The per-body row is a named exclusion until then.

**Verify.** `nice -n 10 ./verify fast` exit 0 on base origin/main 51d2cb92 with this change uncommitted.
`modsource_contract_check` GREEN: 72 source ids, 114 settings keys, 13 rules, 45 controls fired. `test_table_check`
GREEN: 156 WIRED, was 155. `design_chain_check` asked for no ledger entry, because no new ADR was added.

**Not done here.** B743 to B745. The FINDINGs as spec edits. The clean room's spec copy (nothing to deliver: 0
differences). cleanroom-engine's spec copy is unread by either delivery leg, a possible follow-up.

## Addendum: the verifier's round (plant anchors)

**Finding (verified before fixing).** The verifier found that benign spec edits turned the gate red with 0 findings
and blamed a control. Reproduced in memory on the committed check: rewording MS-8's `wheel` row ("(MIDI CC 1)" to
"(CC 1)") or its ruling cell, renaming E.5's `lfoN.rate`, `lfoN.smooth` or E.6's `kuro.anchor`, relabelling
`xy.seed` or section 5's `voice.gravity`, and amending `kuro.R`'s ruling cell each gave 0 findings and one or two
"its anchor is gone" reds. Cause: every plant quoted spec text (whole rows, labels) and required the quote once.

**Fix.**
- Plants now find their rows by role in what `check_spec` read: the first single-id MS-8 row, the first M settings
  row, the row MS-41 names `vel` in, a clause's own line (MS-11, MK-5, MR-1, MS-40), the first Appendix E heading
  other than E.1 and E.10. Edits are whole-line swaps inside the chosen row or clause line. The planted source
  tables carry this file's own row, not `wheel`'s.
- A plant whose role is gone prints `HOLE ... NOT a pass`, not red. The floor that keeps this honest: every BLOCK tag
  must have one plant that ran and fired this run, or the gate is red (TEST-STANDARD §3 item 6). Proven both ways:
  replacing E.7's per-body row with a keyed row reads green with one HOLE; an extra tag with no plant reads red.
- The plants that quote this file's own constants (MS41_PHRASE, DEST_MORPH_PHRASES, MS12_SCOPE, PER_BODY_ROW) stay;
  those phrases are what the rules require, so their absence is already red under the rule.
- The lab's positive control appends its planted DESTS entry, so B737's edits to the lab cannot remove its anchor.
- The delivery lag control drops a role-chosen single-id row (it was `kuro.R`'s quoted row).
- The controls count is now counted as they run: 44 (39 plants, the sub/noise expansion control, delivery
  self-comparison and lag, lab positive and quiet). The first build printed 45 from a fixed `n + 6`.
- TRIAGE B742-anchors: normal × minor → structural anchors + HOLE + per-rule floor. The verifier's reword went red
  with 0 findings; a HOLE prints every run, and the floor keeps one plant per rule.

**Evidence.** The same eleven benign edits now read 0 findings, 0 control reds, 0 HOLEs. A spacing change inside
`xy.x`'s id cell still reads red, because it is a real src-ids finding (the expander's comma list): that edit is not
benign. Each of the 39 plants was traced to a message under its own tag naming its own target.

**Verify (this round).** `nice -n 10 ./verify fast` exit 0 with the fix uncommitted on c98e631b.
`modsource_contract_check` GREEN, 44 controls passed, 0 HOLE. `test_table_check` GREEN (156 WIRED).
