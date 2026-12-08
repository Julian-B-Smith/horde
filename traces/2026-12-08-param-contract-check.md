# 2026-12-08: the parameter contract checked on ingest (ADR-429, B741), and the modularity contract's home

**What changed.**
- New `tools/param_contract_check.py`, wired in `./verify fast`:
  - It holds every SPEC-ENGINE section-5 row to 16 rules, each with its own tag and must-fail plant (29 plants in all). The rules cover rate, PV, class, the stepped-row rules, law ranges, reserved rows, key collisions, MO-26's sources, PA-4 and PA-8.
  - It reuses `gen_gui3_controls.read_spec` and `patch_check.read_pa8`; there is no second parser.
  - Its clean-room legs (transcription, delivery) are REPORT and print a HOLE when the clone is absent.
- New `docs/standards/MODULARITY.md`: the contract. Section 1 (engine parameters) is enforced; sections 2 to 5 are visible holes.
- `docs/standards/README.md` gains a row for it.
- DECISIONS.md gains ADR-429, and `docs/design/design-ledger.json` its `not_design` entry. ROADMAP gains B741 (done here) and B742 to B745 (open).
No gate weakened; one check added and wired (ADR-180 §1).

**Why.** The human, 2026-12-08: "every new parameter plays well with the mod matrix and the morph, and that should
be enforced automatically and deterministically upon ingest". Then by poll:
- the same rule binds four more kinds of part;
- the contract lives in MODULARITY.md;
- FOUNDATIONS gets a notice now and a brief later.

**Evidence consulted.**
- Two surveys (the binding clauses in SPEC-ENGINE section 5, MS-12, PA-1 to PA-8, MO-5, MO-9, MO-13, MO-26, IF-3, IF-4, IF-11; and the existing coverage: `gen_gui3_controls --check`, clean-room item 12.1).
- An adversarial critic over the built check found 2 must-fix, 2 should-fix and 6 nits. The fixes:
  - the clean-room legs moved from BLOCK to REPORT;
  - the transcription is compared with the clean room's own spec copy, not horde's;
  - the `structure` tag catches rows `read_spec` never reaches;
  - an unreadable clone is a HOLE, not a skip.
- The cleanroom-tests clone was fetched and read at origin/main d176328, the current head. It shows 15 transcription differences, listed in ADR-429.

**Verify.** `./verify fast` exit 0 (`param_contract_check`: GREEN, 330 rows, 29 plants fired; `test_table_check`: 155 WIRED).

**Not done here.**
- B742 to B745 (the four extension checks).
- The 15 transcription differences, to the test author as a spec item.
- The FOUNDATIONS notice: filed in FOUNDATIONS' mailbox (`integrations/hypersaw/`), not in this repo.
- The three NOTE rules, which await the human.
