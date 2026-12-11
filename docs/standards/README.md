# docs/standards

Adopted engineering standards for horde and the wavetable build. Status of every file: adopted 2026-12-08. Last verified 2026-12-10.

| File | What it is | Ruling |
|---|---|---|
| `TEST-STANDARD.md` | What earns a test: risk classes, BLOCK or REPORT, edge-case triage, cadence. Its appendix is the 2026-12-08 triage list of every inventoried test family, with the 17 accepted rulings. The appendix is a dated snapshot, not a living document. | ADR-426 |
| `LINT-SPEC.md` | The sixteen deterministic lint rules, the shrink-only baseline and the four rulings on when and how they start. | ADR-427 |
| `MODULARITY.md` | What a new part declares on ingest, and the check and plant that hold it there. Sections 1, 2 and 5 (engine parameters; modulation sources and modulator settings; presets and saved state) are enforced; sections 3 and 4 (FX module parameters, chart components) are visible holes, rows B743 and B744. | ADR-429 |
| `STYLE-GUIDE.md` | The coding style guide for an agent starting cold; `[LINT-nn]` marks lines a lint rule enforces. | ADR-427 |

Counts and commit hashes inside these files are measurements on 2026-12-08 (horde 572750cc and the wavetable build) and age. The PR that lands a lint rule regenerates its count (LINT-SPEC).
