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
