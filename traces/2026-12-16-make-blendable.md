# 2026-12-16 — B751: Make blendable (ADR-432)

- **Queue item:** ROADMAP B751 (ADR-432). This PR does the records only. The GUI session's sheet, the lead's
  silent-partner table and check (the next SPEC-ENGINE round) and the FX rows (after FX resumes, ADR-421) come after.
- **Why:** The human, 2026-12-15, proposed a "make blendable" procedure: replace "off" at some corners with "on" plus
  0 % mix, list what can't be made blendable in the morph panel, and offer to normalise each to a corner. The lead's
  study the same day found the on/off half already ruled six times (B49, B65, B232, ADR-376, ADR-410 r1, GUI-82) as
  a play-time fade (MO-26, MO-29, RC-5.2), and put four questions. The human answered all four by poll on 2026-12-16,
  each with the recommended option.
- **What changed:**
  - `DECISIONS.md`: ADR-432 (context, the four rulings verbatim with the rejected options, what follows by owner, the
    lead's readings R1 and R2, CPU, state, FX-device consequence, and what is not decided here).
  - `ROADMAP.md`: B751, after B750.
  - `docs/design/design-ledger.json`: ADR-432's `not_design` entry, after ADR-431's. Nothing else under `docs/design/`.
  - This trace.
- **Evidence consulted:**
  - The lead's study (scratch, not tracked): the proposal, its prior-rulings survey and its per-row class table, read
    at `origin/main` 59eb9e62, each claim checked by two critics.
  - Re-checked here at `origin/main` 59eb9e62 for each citation in ADR-432: ROADMAP.md:7187, :7296, :7307;
    DECISIONS.md:7092, :10688, :13221, :13615, :14101, :14107, :14442, :15182, :15273;
    `specs/SPEC-ENGINE.md` MO-7 :2039 ("the lowest corner on a tie"), MO-13 :2050, MO-26 :2137, MO-28 :2161,
    MO-29 :2162, RC-5.2 :741, RC-6.3 :753, SN-9 :666, MR-4 :2407; `docs/design/gui3/ENGINE-NEEDS.md`:63 (GN-66);
    `docs/design-system/master/components/MorphInspector/README.md`:12 (SET ALL FOUR, "refused whole if any corner it
    would change is locked"); `docs/design/gui3.html`:729 (ADR-320 r4's set button, refused whole as SET ALL FOUR is);
    `docs/proposals/rack-slot-contract.md`:184 (§4, RS-4); `docs/design/demo/demo-host.js`:270-275 and
    `docs/design/demo/fx-chain.js`:127-135 (the own-mix gap hypothesis).
  - The next free numbers on `origin/main`: ADR-431 and B750 were the last.
- **Did not fit / left open:**
  - Ruling 3's "average" does not name the domain it is taken in for a knob with a non-linear law; ADR-432 states
    only what the ruling and MO-7's tie rule say. The SPEC-ENGINE round that writes the table states it, or asks.
  - The module questions (Shriek, Kiln, Echo) are queued, not filed, per the FX pause; the RS-4 field needs the
    human's gate when FX resumes.
  - The GUI-82 own-mix gap is a hypothesis read from the demo's code, not tested; it goes to the GUI session.
- **Verify:** `nice -n 10 ./verify fast` runs on the committed tree under the shared verify lock; its summary is
  quoted in the PR body, since this line cannot carry the hash of the commit that contains it.

## Review round 1 (2026-12-16): an independent critic's review of 4a8cb9fa, applied

- **Verdict:** PASS, no must-fix. Its script matched all 26 quoted strings against ADR-432 verbatim, and it re-read
  every cited line at `origin/main` 59eb9e62. `design_chain_check`, `roadmap_check` and `private_name_check` were green
  on the branch.
- **Applied (should-fix 1):** ADR-432's "On + 0 % mix" bullet said a source *or slot* that is off costs nothing and
  cited only RC-6.3, which covers sources. It now cites RC-6.3 :753 for sources and RC-5.2 :741 (off is true bypass:
  the module and every I/O gain leave the path) for slots.
- **Applied (should-fix 2):** the blank line before the `## ADR-432` heading, as every other ADR heading has.
- **Applied in part (should-fix 3):** the critic asked for the verify result in this trace. The push gate (`act push`)
  checks the verify record's tree fingerprint against the tree pushed, so a result written into this file would
  change the tree it describes. The result goes in the PR body, as this trace's Verify line says and as
  2026-12-15-fm-grid-adr431.md round 3 did.
- **Verify, round 1:** `nice -n 10 ./verify fast` on the committed tree with these edits, under the shared verify
  lock, before the push; quoted verbatim in the PR body.
