# 2026-12-24 — The old engine's reference renders and their two tools are deleted (B760, B761)

- **Queue item:** ROADMAP B760; B761 asked for one explicit line from the human for `engine2/data`'s render records.
  The line, 2026-12-24, by poll: "Delete the records with the two tools that use them?" "Yes, delete them". Branch
  `blade-3-renders`, cut from `origin/main` at `96be35ad`. Delegated by the lead to a scoped implementer.
- **Why:** the records freeze how the retired blade engine played the old bank, and ADR-424 ruled that the old bank is
  no yardstick. 7 tracked files, 36,813 lines. Only 1,187 of those lines are code.

**What was deleted**

| what | files | lines |
|---|---|---|
| `engine2/data/reference-renders/`: `manifest.json`, `manifest-48k.json`, `parameters.json` | 3 | 35,492 (data) |
| the same directory's `README.md` and `.gitignore` | 2 | 134 |
| `tools/engine2_differential.mjs` | 1 | 709 (539 without comments and blanks) |
| `tools/engine2_reference_renders.mjs` | 1 | 478 (371 without comments and blanks) |

**What changed with them**
- `verify`: the two blocks that ran the tools, and one word in the clean-room block's comment.
- `docs/armor/goldens.json`: the three entries of the deleted files. The tool has no command for a removal, so a script
  loaded and saved the file, after proving that this rewrites the untouched file byte for byte: 27 deleted lines, none
  added.
- `tools/golden_registry_check.py`: its three plants that used the renders. The new `.json` is planted in `engine2/data/`.
  The dropped entry and the vanished file now use two surviving goldens, `tools/state_fields.json` and
  `tools/state_defaults.lock.json`. Each still reads red by the same tag.
- `tools/engine2_cleanroom.sh` and `engine2/CLEANROOM.md`: the sparse pattern for the deleted directory.
  `tools/engine2_cleanroom_check.py`: the control that handed the builder the reference renders now hands over the
  version-0 states, the test author's other data. No control covered those before.
- `engine2/data/README.md`: the row of the deleted directory.
- `docs/port/differential-report.md`, `docs/proposals/cpu-eval-framework.md`, `docs/H2-PLAN.md`,
  `docs/standards/TEST-STANDARD.md`: a dated line each, saying the tools are gone.
- Not needed: the tolerance registry, the weakening baseline, the sandbox profiles, CODEOWNERS, `ledger_owner_check` and
  `tests/feature_tests.tsv` name none of the seven files.

**Coverage lost, stated**
- **The bank's exact values.** The static check held the sha256 of `engine2/data/bank/presets.json`. Nothing does now.
  Two planted changes of a preset's `detune`, each in range, left `engine2_cleanroom_check`, `golden_registry_check`,
  `patch_check --selftest` and `agent_manual_check` green. The count, the format and the ranges are still checked.
- **The phrase set.** The static check held `phrases.json`'s sha256, its sample times, event order, 12-TET pitch and
  lengths, with five controls. No gate reads that file now: a planted velocity change left the same four checks green.
- **The renders' own metadata**, at both rates: 380 entries each against the bank, the presets, the phrases and the
  settings. It guarded only the deleted files.
- **The differential report.** Nothing in the tree ranks the new engine's bank renders against the old engine's, or
  makes the blind level-matched batch. Its self-test (nine must-fail controls) went with it. The report was never a gate.
- **A golden under `engine2/`.** The registry holds none today, so the plants for a dropped entry and a vanished file
  prove the judge on goldens elsewhere. Rule E2, which finds every `.json` there, keeps its own plant.
- Still held: the envelope presets equal the spec's Appendix A, and `patch_check` pins Appendix B.1's text.

**Evidence**
- **The archive has them.** All seven files have the same git blob on `96be35ad` and on `archive-2026-12-23`, which is on
  the remote at `0cb583ad`. The audio is untouched: the release `engine2-reference-renders-v1` still holds both zips
  (checked 2026-12-24). By the deleted README, each zip carries a copy of its manifest; the zips were not opened.
- **No live reader.** No tracked file imports either tool, and no other tracked file lost its last user, except the
  how-to named under "Left open".
- **The gates are the same list but for two.** The commands `verify` runs, read from its text: 235 before, 233 after. The
  difference is `engine2_reference_renders.mjs --static-check` and `engine2_differential.mjs --selftest`.
- **19 static checks, each run before and after, all exit 0 both times:** golden_registry, engine2_cleanroom,
  engine2_structure, tolerance_registry, weakening, ledger_owner, test_table, include, private_name, armor_coverage,
  roadmap, golden_pin, test_identity, release_path, binary_hygiene, design_chain, `armor_dashboard --check`, sandbox_check
  and param_contract. Three outputs changed: golden_registry (46 entries to 43, "1 of 46" to "1 of 43", two plants
  renamed), engine2_cleanroom (one control renamed) and test_identity (433 files to 431).
- **The re-planted clean-room control is not blind.** With the check's version-0 rule emptied, that control fails. With
  the recipe's version-0 exclusion removed, the recipe's own tree reads red.
- **12 more, after only:** license_audit, engine_enrolment, h2_rules, playbook, banned_api, nan_latch, module_neutral,
  build_flags, h2_rt_lint, agent_manual, store_logs and param_id_lock, all exit 0.

**Verify:** not run here, by the brief; the lead runs `./verify`.

**Left open**
- `docs/port/differential-report.md` describes only the deleted tool. It carries a note and could be deleted.
- `specs/SPEC-ENGINE.md` (protected) still gives the test author the reference renders (10.1, QS-4) and names the
  differential report in 10.6 item 3. ROADMAP B523 still asks for one run of it.
- `tools/engine2_cleanroom.sh` on a `<ref>` older than this commit would now hand the builder that ref's render metadata.
  The script says to use that commit's own copy.
- **Open question:** whether the bank and the phrase set should get a hash pin. It would be a few lines in
  `engine2_cleanroom_check`; it is new coverage and was not done here.
