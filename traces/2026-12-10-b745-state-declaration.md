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

## Review fixes, 2026-12-11 (supersedes the parts above it contradicts)

Origin: horde lead session, 2026-12-11, two reviews of 2ab95699 (NOT READY; REWORK), each finding checked against the
tree and the rulings before it was applied. Code commit dc68854e.

- **The legacy shell is out of the gate.** ADR-209 item 1 (RULED 2026-10-10): "Legacy gets no new gates. It still gets
  fixes (ADR-207)." The first build gated src/hypersaw_clap.cpp, src/gui/preset_store.h and src/swarmfx_clap.cpp and
  asked the human (Q3) a question that ruling already answered. Removed: their 10 writers, 40 fields, 4 families, 286
  frozen `legacy:` lock entries, `frozen` and `legacy-shell` from the vocabulary, src/ from the census, the legacy
  runtime corpus. A NOTE cites ADR-209 item 1, ADR-186 and ADR-197. Now 9 writers (4 built), 53 fields (19 built), 385
  defaults.
- **Detector-shares-assumption, the reader.** The first reader saw only `+=`, `=`, argument passing and `return x +`,
  and read only the first key-bearing literal of a statement, and every plant wrote in exactly that shape. Now every
  literal is rendered in order (adjacent literals joined, other expressions gaps, snprintf's format with conversions as
  gaps); `.append(` reads like `+=`; `.insert(`, `.push_back(`, `.assign(`, `.replace(`, an indexed write or `<<` is red
  unless a form names it; a key-bearing line that starts with a computed value is red. The real tree's tokens are
  unchanged (compared writer by writer before and after).
- **state_save is read.** `preview.host`, the plug-in's `state_save`: its one write is the delegation to write_state, so
  `write_state(saved) + "tempo 120\n"` is red.
- **Census:** brace-initialised state tables, `std::fstream`, write-mode `open`, `NSUserDefaults`, `writeToFile:` and
  `writeToURL:`, `CFPreferencesSet`.
- **Runtime:** each dumped chunk names the build that saved it (`chunk-<pid>-<n>-<origin>.txt`) and that build's host
  parameter table sits beside it (`params-<pid>-<origin>.tsv`, smoke's Loaded::open); an engine-row id no host
  parameter has is red (a reserved row reappearing, F3 reversed); plant-build chunks are excluded and counted;
  bridge_test's ids are synthetic and are not mapped. No chunk: `KIT-GATE skipped:` and PARTIAL, never GREEN, and full
  runs the leg through `gate` so the receipt shows it. `HORDE_STATE_DUMP_DIR` is unset when rack_check fails too.
- **Plants and controls:** 48. A plant must ADD a finding under its tag to the real tree's reading, and a twin must add
  none (a declared token written with `.append`, an unbuilt `morph tilt`, an approval under an ADR that names
  `morph.temperature`, a well-formed save with known ids), so a red tree misleads neither. Anchors match with whitespace
  ignored (the five reformattings the review tried now read green); a declaration a plant names that is gone reports
  the plant vacuous instead of a StopIteration traceback.
- **R4:** an approval's ADR must name the member it changes (ADR-429 approving a temperature change is now red). The
  defaults lock is an owned ledger (tools/ledger_owner_check.py LEDGERS, .github/CODEOWNERS; ADR-209 item 3) and
  state_contract_check.py a guard, as param_id_lock and its check are. Both edited files are code-owned: the PR needs
  the human's review.
- **Declaration against the rulings:** `fx parity classes` removed (RC-5 and RS-6.4: the module computes it when a
  corner's patch is loaded or written, X118; MO-31 does not save it); `wavetable recipe` replaces `wavetable import
  recipe` (WT-42: every referenced table is a recipe; WT-45; WT- ids now resolve in SPEC-WAVETABLE); `mod` split per
  corner and per patch (MS-36); `fx.device` carries `open` (X126, ADR-418's readings); Q1 lists all five added scope
  words and WT-45's "device-wide storage"; the R4 reading cites OU-3, IF-14 (a), ADR-209 item 6 and F2's silent moves;
  the load NOTE prints the count (1 of 19 built fields names a test). `HORDE_ENGINE2_REPO` replaces the new variable.
- **The map** the acceptance asks for ("Maps the existing patch, state and preset checks first") is MODULARITY §5's
  table: state_check, statefix_check, presetstore_check (legacy), patch_check, state_budget_check, bridge_test, smoke,
  rack_test and the two restore-order checks, each with what it holds.
- **Not changed, for the lead:** whether a gone plant anchor should print a HOLE rather than red (TEST-STANDARD "Did
  not run"); section 1's param_contract_check makes it red, and this check follows it.
- **C++:** state_dump.h, smoke.cpp and bridge_test.cpp pass `clang++ -std=c++20 -fsyntax-only` against the pinned
  engine's headers (smoke clean; bridge_test's one error is `HORDE_PREVIEW_FIXTURES`, a CMake definition). Neither was
  built or run: `./verify full` was NOT run (the machine is loaded; full needs the preview build). B745 stays IN
  PROGRESS until it is green.
- **Verify:** `nice -n 10 ./verify fast` on dc68854e: exit 0; "verify timings: total 440 s; slowest: gui3_seam 294 s,
  build_flags 186 s, gui3_browser 131 s" and "verify: 7 gates recorded, 3 skipped: sluice_hold, license_audit,
  choc_patch". The check's own line: "state_contract_check: GREEN (static rules), 9 writers (4 built), 53 declared
  fields (19 built), 19 emitted tokens attributed and declared, 385 defaults held by the lock, 15 clauses pinned; 48
  plants fired and twins read zero under their own tags (9 rules); runtime: HOLE in fast, ./verify full reads the real
  saves". `./verify full` NOT run.

## Review round 2, 2026-12-11 (supersedes the parts above it contradicts)

Origin: horde lead session, 2026-12-11, B745 round 2 (ADR-429 M1): the first real run of the runtime leg at e6722faa and
two reviews of it (NOT READY; NOT READY), each finding checked against the tree, the corpus and the rulings first.

- **Runtime leg, first real run (e6722faa): GREEN.** rack_check exit 0, then `--runtime` over 1,413 real saves (781
  horde-engine-preview, 605 preview-testmods, 12 preview-testfx-default, 8 bridge_test, 4 preview-rtsan, 3
  preview-testfx), 360 plant-build saves excluded, zero findings. Weir and Scape are off their pins on this machine
  (Weir 011c0267 against 92ff8af8, Scape 985bfa4b against 8350fb8a), so rack_check ran with HORDE_WEIR_DIR and
  HORDE_SCAPE_DIR on clones at the pins. `./verify full` here is red at rack_check until they are.
- **Must-fix, all confirmed and fixed:**
  - A form matched a statement by substring, so `text += line2`, `text += '\n' + tempo_line(s)`, a computed key on the
    id statement, `put_num(text, v), text += k` and `text += kTilt + num(w.x)` read green. A form is now `is`: one
    statement exactly (whitespace outside literals aside), and `times` statements (a copied id loop is red). A line that
    starts with a computed value is unread, so red.
  - The runtime id rule read only `<id>` lines. Fields now name their id word (`id_at`): morph corner, mode, waypoints
    and lock lines are held to the build's host table too. The real corpus: 9,534 corner, 542 mode, 7 waypoints and 7
    lock ids, none outside their tables.
  - A value added to an existing line was invisible. Each built line field declares `values`; a line a statement writes
    whole is counted statically, every real line at runtime; the header's version constants must spell the declared
    `versions` (2, 4, 7) and a real header must carry one; each real fx.key and fx.device address must be a key of its
    slot's module, of the class that line saves, in the manifest at its pin. The docstring and this trace's "every write
    shape read" overclaimed; both now name the blind spots (helper bodies; a literal FX address, statically).
  - The census missed `clap_plugin_state` without `_t`, through `auto`, the context extension, files in
    subdirectories and outside *.cpp/*.h/*.mm, and tools/rack/test/passthrough_adapter.cpp. It now reads every C, C++
    and Objective-C file git would track under tools/engine-preview and tools/rack, by one pattern matcher for the tree
    and the plants; the two rack test executables are excluded with their reason.
  - R4 contradicted ADR-418 r5 (DECISIONS.md, ADR-418 item 5: "so re-voicing the bank or changing a default never
    changes a saved Set"). `pre-release` is now refused everywhere; the question R4 asks only whether an absolute field
    may take it after stage B. The lock holds no approval, so nothing in the tree moves.
- **Should-fix, applied:** a reference, pointer or `#define` that writes a sink is red; every newline escape splits a
  line; preprocessor lines are blanked; an unmapped build or module makes the runtime PARTIAL with `KIT-GATE skipped:`;
  plant builds are those with `plant` as a hyphen-separated word (build.sh's names); plants for the two unplanted runtime
  branches; `createFileAtPath:` and an fopen with a variable mode; WT-51 (`table dictionary` patch-once,
  `oscN.wt.table` per corner; `wavetable name` removed, since no WT clause rules a saved name); the B398 fields' load
  legs n/a; nine unused vocabulary entries removed (Q1 now asks about three); page localStorage a NOTE, not red (the GUI
  session's file, ADR-336; its plant goes with the rule); F2 and the code-constant bases print as HOLE; Q1, Q4 and R4
  are one line each with a recommendation, X126 and X103 referenced, not asked again; MODULARITY §5's map gains
  host_id_ledger_check (horde 2) and param_id_lock_check (legacy: it reads src/hypersaw_clap.cpp); state_dump.h's
  comment; MODULARITY's date.
- **Rejected or narrowed, with evidence:** the migration goldens are not "chunk versions 1 to 7":
  fixtures/migration-goldens.json holds two renders, v5-filter-alone and v6-scape-alone, and smoke's migration checks
  load the pre-B714 version 5 and 6 chunks; the map says that. Whether the two data files move to golden_registry_check's
  EXCLUDED (as tools/param_id_lock.json is) is an exclusion, a gate edit (ADR-180 section 1), so it stays the lead's;
  `prototype_parity_at_pin` is the only non-independent kind KINDS allows (tools/golden_registry_check.py:74).
- **Correction to round 1's text:** "Both edited files are code-owned: the PR needs the human's review" overstated it.
  Ownership is recorded (CODEOWNERS, LEDGERS), not enforced: ADR-211 "Unchanged" keeps "require code-owner review" off
  until agent PRs come from the machine account.
- **Plants:** 78 (was 48), each adding a finding under its own tag and reason to the real tree's reading, the twins
  adding none (instrumented run). On copies of the real chunk-30677-691 with its params table: the unedited copy GREEN;
  a reserved id 4864 on a corner line, on a lock line, `fx.device 1 nosuch.key 0 0` and header version 9 each RED with
  exit 1; the params table removed with `4864 0.5` added: PARTIAL, `KIT-GATE skipped:`, exit 0.
- **Verify:** `nice -n 10 ./verify fast` on the round-2 tree: exit 0; "verify timings: total 279 s; slowest: gui3_seam
  204 s, build_flags 122 s, gui3_browser 106 s" and "verify: 7 gates recorded, 3 skipped: sluice_hold, license_audit,
  choc_patch". The check's own line in fast: "GREEN (static rules), 9 writers (4 built), 53 declared fields (19 built),
  19 emitted tokens attributed and declared, 385 defaults held by the lock, 15 clauses pinned; 78 plants fired and twins
  read zero under their own tags (9 rules)". Its runtime leg over the same 1,413 real saves (state_dump.h changed only in
  a comment, so the corpus stands): GREEN, "runtime: 1413 real saves read with zero findings", stderr empty.
  `./verify full` NOT run: B745 stays IN PROGRESS until it is green.
