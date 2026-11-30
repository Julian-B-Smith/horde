# mailbox-fx-gui-r2 — answered_by in the fleet's form; the monitor's blind spot on the state-budgets thread recorded

Origin: horde (HYPERSAW) lead session, 2026-11-29, the FX-module GUI mailbox sweep; executed by the implementer on
the lead's brief, review round 2. This entry corrects `traces/2026-11-29-mailbox-fx-gui.md` (traces are append-only)
and does not replace it.

- **Queue item:** unqueued for now, as in the first trace. The lead writes B721 and B722.
- **Why:** the round 2 review found three faults:
  - The first trace was wrong about `answered_by`, and the values it wrote did not parse.
  - Committing Bulwark's seq 37 hides a whole thread from the governor monitor.
  - The Maw seq 53 draft treated Shriek's Q-047 as still to come.
- **Corrections to the first trace:**
  - **`answered_by` has readers.** The first trace's open question said "No scan reads it today". That is false.
    autonomous `governor/ball_scan.py` reads it in two places:
    - `_threads` reads it as a thread edge (:65, :130). Its docstring counts 22 fleet uses.
    - `frontmatter_lies` reads it with `^answered_by:\s*(\S+)\s*$` and expects one filename in the same folder.

    The fleet form is a bare filename, for example `answered_by: response-note-stream.md` in Arp's
    `integrations/hypersaw/notice-note-stream.md`. The glossed values from `7d66eb20` (`<id> (seq N, <path>)`) split
    into junk targets in `_refs` (:53-59).
  - **`e9bb4212`** rewrites the twelve values, frontmatter only:
    - Nine answers sit in the same folder of horde's tree. Their values are now that filename.
    - Three answers sit in a sibling's tree: maw/brief-pad-macros, maw/brief-xy-pad and weir/notice-ring. Their
      values are now a bare id with a trailing `# seq N, in <module>'s tree` comment. `_refs` drops everything after
      `#`.

    Each filename was checked to exist beside its file. Each id was read from the sibling's origin/main.
- **The monitor no longer sees the state-budgets thread.**
  - **The cause.** `_threads` joins every file that shares an id (:99). horde's ruling notice
    `hypersaw-notice-state-budgets-ruled` has a copy in six modules' folders, so all six exchanges form one thread of
    21 files. `scan_repo` skips a thread when any member is terminal (:376). The monitor calls `scan_repo` at
    `governor/monitor.py:232`. `997d9ed5` commits Bulwark's seq 37 (`status: shipped`), so after the merge the
    monitor reports none of that thread's balls.
  - **The fix is not ours to make.** Bulwark's file is left as filed: committing it is still the right act, and its
    status is Bulwark's.
  - **Who tracks the balls.** B722 item 12 tracks by hand each live ball on horde in that thread until 2026-12-11:
    - Kiln seq 12 and seq 13.
    - Mangle seq 8.
    - Shriek seq 49.
    - Scape seq 11.
  - **The brief.** hypersaw-020 to autonomous asks for two changes:
    - Merge by a shared id only inside one correspondent folder.
    - A terminal status closes only its own sub-thread.

    It is drafted outside the repo for the lead to file.
- **Maw seq 53 draft corrected.** Q-047 landed on Maw main on 2026-11-28 (c1d79b4, merged in PR #151 as f1fede5;
  Maw ROADMAP Q-047 "DONE 2026-11-28"). horde's `docs/design/maw-horde-lab.html` was last changed in 0bcce252 on
  2026-10-28, so it still has the pre-D-102 reset and needs a fresh copy now. The draft's ball is now `none`. The
  re-copy goes to the GUI session in B721, because `docs/design/**` is the GUI session's (ADR-336).
- **Evidence consulted:**
  - autonomous `governor/ball_scan.py` (origin/main 483535f) and `governor/monitor.py:232`.
  - Maw origin/main d4b9a30: `git log -- lab/core.js` and ROADMAP Q-047.
  - horde `git log -- docs/design/maw-horde-lab.html`.
  - Each `answered_by` target's frontmatter.
- **`scan_repo` on exports.** It was run read-only on `git archive` exports, with `today` = 2026-11-29 and names
  horde and hypersaw:
  - **origin/main:** 32 lines. Among them: `kiln bulwark-response-state-budgets | hypersaw | ours=True | responded`.
  - **Old HEAD (`d4252e29`) and this branch after `e9bb4212`:** identical reports. The rewrite changed no result.
  - **What changes against origin/main:**
    - The state-budgets thread is gone.
    - maw-011, maw-012 and weir-notice-interface are discharged: these are the headers fixed on purpose.
    - maw-notice-reset-history-free (seq 52, newly committed) appears.
  - **Control:** the same branch with only seq 37's status set to `filed` brings the thread back
    (`maw bulwark-response-state-budgets | horde | ours=True | answered`).
- **Alternatives rejected:**
  - Editing the first trace in place. The provenance skill makes traces append-only.
  - Changing Bulwark's `status:`. It is Bulwark's to set.
  - Filing hypersaw-020 into autonomous's tree from this dispatch. This batch drafts every write outside horde's tree
    and the lead files them.
- **Verify:** `nice -n 10 ./verify fast` at this trace's commit. The exit code and hash are in the hand-back, because
  a trace cannot hold the hash of its own commit.
- **Open questions:**
  - Whether the lead files hypersaw-020 as drafted.
  - Whether B722 item 12's hand tracking should end earlier, when autonomous fixes `_threads`.
