# B745: presets and saved state declare every field (MODULARITY §5 ENFORCED)

Origin: horde lead session, 2026-12-10, ROADMAP B745 (ADR-429 M1; ADR-418, ADR-197). Built from the lead's read-only
mapping design on origin/main 770d8765, on branch b745-state-declaration.

- **What changed:**
  - `tools/state_fields.json`: the declaration. A closed vocabulary (owner, scope, load on host / patch / absent,
    migration, status, diff bases), 18 writers (12 built: the preview's chunk, the morph's lines, the rack's fx section,
    the legacy shell's chunk, preset JSON, morph JSON, two corner-preset writers, the store's kinds, the factory install,
    SWARM-FX; unbuilt: the engine's IF-4 document, the B398 patch document, the FX device's document; non-state: the
    preview's session log, the legacy panic dump, and the live state the spec rules never saved), 93 fields (59 built),
    families over section 5, kRows, the slot table's manifests and the legacy tables, 15 pinned clauses, the open
    questions and findings.
  - `tools/state_defaults.lock.json`: 671 defaults and diff bases, append-only, with ADR-backed approvals
    (`--approve-default`); `legacy:` entries are frozen and admit none.
  - `tools/state_contract_check.py`: nine BLOCK rules (structure, undeclared, unwritten, attributes, family, defaults,
    census, clause-reading, runtime), one REPORT leg (the clean room's IF-4 writer), 36 must-fail plants every run with
    the real tree as each rule's must-read-zero control (and an `unbuilt` twin of the `unwritten` plant that must read
    zero). Wired in `./verify fast`; `./verify full` runs `--runtime` over the chunks rack_check's part C saves.
  - `tools/engine-preview/state_dump.h` plus one-line hooks in `bridge_test.cpp` (its eight saves go through
    `saved_chunk`) and `smoke.cpp` (`save_to` and the one direct save): each chunk is also written to
    `$HORDE_STATE_DUMP_DIR` when set. Test code only; nothing in `src/` or the plug-in changes.
  - `docs/standards/MODULARITY.md` §5 rewritten to ENFORCED in §1's style; `docs/standards/README.md` updated.
  - Registered the two new data files in `docs/armor/goldens.json` (not credited as independent), listed the lock in
    `tools/ledger_owner_check.py` KNOWN_UNLISTED (its designed path for a pin the human has not ruled on: printed every
    run, not owned), and removed two `# noqa: E402` markers weakening_check counted. The first `./verify fast` run was
    red on exactly these three (golden_registry_check UNREGISTERED x2, ledger_owner_check, weakening_check suppress
    0 -> 2); nothing was excluded, skipped or relaxed to clear them.
- **Why:** ADR-429 M1: a field no declaration names must fail; ADR-197: a default change carries an ADR and a migration;
  ADR-418: what a save holds and how it loads is declared, not assumed. Before this, nothing failed when a writer gained
  a field, and no check held owner, scope or migration for any field (the design's section 3 map).
- **Where the design was wrong against the code (the code followed):**
  - The preview's diff base is the pinned clean-room engine's `data/bank/presets.json` (through gen_bank, at
    `fixtures/migration-goldens.json`'s `engine`) plus `demo_bank.json`, not horde's `engine2/data/bank/presets.json`,
    which the preview never reads. The lock holds the demo bank's hash and the pinned engine commit.
  - The legacy shell has two more writers the design missed: `cornerJson` and `liveCornerJson` (corner presets,
    ADR-105), found when the factory corner presets' `cornerPreset` member read as undeclared in the runtime leg. Both
    are declared and frozen.
  - Evidence is `path::text that must occur there`, not `path:line`: a line number drifts silently inside the file, a
    text anchor fails when its text goes.
  - The runtime plant runs on an in-memory chunk rather than a new `HORDE_PREVIEW_PLANT_STATE_EXTRA_LINE` build: one
    more plug-in target in build.sh for a plant of the tokeniser is not worth it (TEST-STANDARD §4 item 3); the control
    is the real corpus.
  - The legacy runtime corpus runs in fast, from bytes the product wrote (tests/state_fixtures chunks, the 45 factory
    presets); state_check gets no dump hook (the fixtures are its corpus).
- **Evidence consulted:** MODULARITY.md, TEST-STANDARD.md, ADR-186, ADR-197, ADR-418, ADR-421, ADR-426, ADR-429;
  SPEC-ENGINE IF-4, IF-12, IF-14, OU-3, RC-9.3, RC-11.1, MS-36, MO-11, MO-21, MO-24, MO-28 to MO-31, D.2, 5.1; the rack-slot
  contract RS-4.5; the writers named above; `tools/rack/slot_table.cpp` (class routing, the slot io pair, flip
  constants); the clean room's `engine2/core/state/document.cpp` at origin/main 39f8951 (0 differences, REPORT).
  `bridge_test.cpp` and `smoke.cpp` with the hooks pass `clang++ -std=c++20 -fsyntax-only` against the pinned engine's
  headers (exported to scratch with git archive); neither was built or run here (full is human-paced).
- **TRIAGE B745-runtime:** plausible misuse x severe -> BLOCK through the generic guard (the static rules in fast, the
  runtime leg in full) - a writer gaining an unread field is the case the static extractor is policed for.
- **Open questions (printed as NOTE every run):** Q1 the scope vocabulary; Q2 the engine's Device rows other than
  quality; Q3 the legacy shell in (frozen, applied) or out; Q4 page storage keys; and the lead's reading that a default
  change always needs an ADR, with `pre-release` as its migration until the first release. Also for the human: whether
  the defaults lock is an owned ledger (LEDGERS + CODEOWNERS) and whether the declaration belongs in
  golden_registry_check's EXCLUDED rather than the registry (each a gate edit, so not made here).
- **Verify:** `nice -n 10 ./verify fast` on 1573a9d6: exit 0; "verify timings: total 243 s; slowest: gui3_seam 167 s,
  build_flags 100 s, gui3_browser 97 s" and "verify: 7 gates recorded, 3 skipped: sluice_hold, license_audit,
  choc_patch". The check's own line: "state_contract_check: GREEN, 18 writers (12 built), 93 declared fields (59 built),
  58 emitted tokens attributed and declared, 671 defaults held by the lock, 15 clauses pinned, 48 legacy saves read with
  zero undeclared tokens; 36 must-fail plants fired under their own tags (9 rules)". `./verify full` (and so the
  preview runtime leg against real bridge_test and smoke chunks) was NOT run: human-paced, needs the engine build.
