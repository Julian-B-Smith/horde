# halve-records — the spent documents leave the tree (ADR-436, batch 2)

- **Queue item:** ROADMAP B760.
- **Why:** The human ruled the safe list may go behind an archive tag (ADR-436 ruling 3, 2026-12-23). This is its
  documents part: old traces, spent briefs, reports and proposals, the engine audit's raw exports, and WARP. None of
  it is code, so it doesn't count toward ruling 1's target.
- **What changed:** 609 files deleted, 50,401 lines by git's count. No gate, tool or build file is touched.
  - **Traces up to 2026-11-30 that no live file cites:** 546 files, 32,794 lines. "Live" is every tracked file except
    `DECISIONS.md`, `ROADMAP.md`, `traces/`, `docs/audits/`, `integrations/`, `briefs/` and `audits/`; a citation is
    the path or the bare name. ADR-436 says 33,530 lines (554 files), which counts path citations only. Eight more
    files (736 lines) are cited by bare name and stay:
    `2026-09-20-subosc-six-notes` (LIBRARY), `2026-09-22-b208-modulator-lab` and `2026-09-23-b226-modulator-lab-2`
    (`docs/design/shape-lab-mod.html`, `tools/measure_modsources.cpp`), `2026-09-27-b301-labs-wheel-scroll`
    (`tools/labharness/lab_wheel_scroll_check.mjs`), `2026-09-29-b376-engine-audit` (`docs/design/engine-audit.html`),
    `2026-09-30-b377-envelope-lab-r2` (`docs/design/envelope-hierarchy-lab.html`), `2026-10-01-b386-legacy-roundup`
    (`docs/design/legacy-roundup.html`), and `2026-10-10-repo-audit` (`tools/parity_floor_check.py`,
    `tools/scenario_floor.h`; those two may mean the audit of the same name, so it stays).
  - **Spent documents:** 59 files, 9,426 lines: `briefs/`, `audits/2026-08-13/seams.yaml`, nine of the eleven files in
    `docs/reports/`, four research notes, a day plan, a received demo page, three of the four drafts in
    `docs/integrations/`, 19 proposals and round notes, and five superseded audit files.
  - **The engine audit's two decision exports:** 7,763 lines (7,761 in ADR-436, which leaves out a last line with no newline).
  - **WARP:** `reference/distortion-engine.html` and `specs/SPEC-DISTORTION.md`, 418 lines. The human lifted the
    spec's protection for this deletion.
  - **References:** CLAUDE.md (WARP's paragraph and the protected list), `docs/PARKED.md` entry 20, `index.html`
    (the WARP card), `INTEGRATION-STANDBY.md`, and two waiting proposals (`2026-11-14-domain-trim.md`,
    `2026-11-14-acceptance-l0.md`) now point at the tag or drop the file. `traces/README.md` says how to read an old
    trace from the tag.
- **On the approved list and kept, because something live still needs them:**
  - `docs/proposals/note-processor-preset-format.md` (87 lines): B550 is OPEN and this is the format it names.
  - `docs/audits/2026-09-26-seam-audit.md` (1,012 lines): B277, B280 to B283, B285 and B286 are PROPOSED, and B285
    sends its reader to the audit's section 5 for the work.
  - `docs/change-notes/2026-07-18-update-001-effects-brief.md` (33 lines): the first line of `specs/SPEC-EFFECTS.md`,
    a protected file, says the packet is archived in that folder.
- **Checked and deleted anyway:** the 2026-11-10 audit (B683 to B691 cite its item numbers, but each row states its
  item in full); B376's exports (OPEN in its status cell, "Lab closed 2026-11-05" in its text); B130's brief (its row
  doesn't cite it).
- **Evidence consulted:** ADR-436; the survey's item list and the refuter's verdicts; a search of the whole tracked
  tree for each file's name; the ROADMAP status of every row that names a deleted document.
- **Alternatives rejected:** rewriting citations inside `DECISIONS.md`, `ROADMAP.md`, the kept traces and audits. They
  are the record as it was written, and the tag resolves them.
- **Verify:** the lead runs `./verify`. Before and after this change the same 44 static checks ran, and all exited 0
  both times (list in the PR report). The lab load sweep now covers 109 pages, not 110: WARP's page is gone. `verify` is unchanged, so the gate list is the same.
- **Left open:**
  - The tag `archive-2026-12-23` must be on the remote before this merges (ADR-436 R1). It didn't exist when this
    branch was cut. Round 2 of the engine audit has no other copy in the tree.
  - Unfinished rows B555, B670, B692, B710 and B711 each cite one or two of the deleted traces; they read from the tag.
  - B376 is OPEN and names both decision exports. Its own text says the lab closed 2026-11-05 (ADR-369) and that the
    19 rows round 2 deferred now live as spec Q31, so the lead can close it in this PR, or add that the exports are in
    the tag. Also, B686's protected-file ledger should be built without `specs/SPEC-DISTORTION.md`.
  - `docs/design/engine-audit.html:52` has a comment naming the round 1 export (the GUI session's file).
  - `.claude/skills/provenance/SKILL.md` says never to delete a trace; ADR-436 is the exception, and the rule's text
    is unchanged here.
  - The folder will refill: nothing prunes traces on a schedule.

## After the review (same day)

- `INTEGRATION-STANDBY.md` said two FOUNDATIONS documents were still drafts awaiting the human. ROADMAP ("EXCHANGES
  FILED AND CLOSED", "B23 UNBLOCKED") says both were filed on 2026-08-09, and the signal-graph brief was answered.
  Both entries now say so. The two deleted drafts match the filed copies in FOUNDATIONS' mailbox line for line apart
  from the frontmatter, so nothing in them was lost.
- `docs/proposals/engine-slots-and-chord-copies.md` holds an idea of the human's that only an audit still named, as
  "never ruled". The later provenance file applies ADR-190 A2 to it: after 1.0. `docs/PARKED.md` entry 29 now records
  the idea and its path in the tag. 28 is skipped because the Window Gate's unmerged branch uses it; whichever
  merges second has a small conflict at the end of that file.
- **Still the lead's:** the archive tag; the ADR-436 entry and the B760 row (this branch cites both and has neither);
  B376. The 14 static checks nearest these edits were run again before and after them, with the same exit codes.
- **Restored by the lead:** `docs/integrations/BRIEF-autonomous-exchange-threading.md` (127 lines). It is a draft for
  the human to pass along, and no filed copy of its first point (thread ids are undefined) was found.
- **ROADMAP, the lead:** B376 is closed and points at the tag; B686 leaves out `specs/SPEC-DISTORTION.md`.
- `docs/PARKED.md` entry 29 sits before 25, not at the end, so it doesn't clash with the open Window Gate PR.
