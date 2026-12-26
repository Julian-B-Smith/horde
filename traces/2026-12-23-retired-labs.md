# 2026-12-23: retired lab pages deleted (GUI-98, ADR-436)

- **What:** 17 pages removed from `docs/design/`; `deleted_labs` added to the design ledger; `tools/gen_lab_index.py` lists
  them; `tools/design_chain_check.py` holds the list (four must-fail plants and one clean control). Eight ledger rows that
  named a deleted lab now carry the tag in their note. Four prose references moved to the tag or reworded.
- **Why:** ADR-436 (halve the code) and the human's answer, 2026-12-23: "Yes, keep Glitch".
- **Evidence:**
  - The tag `archive-2026-12-23` is on the remote at 0cb583ad, an ancestor of main. For all 22 approved files, the blob at the
    tag equals the blob on main at 40fbc3dc.
  - Before the files were removed, the index tool refused the list and the check gave 17 findings; after, both accept it.
  - `git grep` for each page's name finds no code, gate or tool that opens one.
- **Not verified:** the regenerated index was not opened in a browser.
- **Verify:** `./verify fast` (result and hash in the PR).

## 2026-12-24: the second group (GUI-98 A1)

- **What:** mod-lab, feedback-lab, engine-audit, legacy-roundup and `docs/design/logo/support.js` deleted; the logo page, the
  license inventory and its generated page, the design ledger and the index follow. One spent pin leaves `engine_words_check`.
- **Why:** approved by the human with the first group; the tools that read them left main with ADR-436 batch 3.
- **Evidence:** at main 96be35ad each of the five files is the same blob as at the tag. The two support.js copies were
  byte-identical.
  In a browser, the index lists 21 deleted pages with no link to one, and the logo page draws with the shared support.js.
- **Verify:** `./verify fast` (result and hash in the PR).

## 2026-12-26: the blind listening pass (GUI-98 A2)

- **What:** `docs/design/listening-pass.html` and `listening-pass.json` deleted; the design ledger and the index follow.
- **Why:** the human's "Delete it", for when the old engine is gone. The page loads files that leave with `h2/` (B761).
- **Evidence:** at main e013f9ba both files are the same blobs as at the tag `archive-2026-12-23`. No other page in
  `docs/design/` loads either one. `edge-correction-lab.html` still loads `tools/patchspace/metrics.mjs`, which stays.
- **Order:** lands inside the `h2/` deletion, not before it: `./verify full` runs `listening_pass_check` until then.
- **Verify:** the deletion PR's own run.
