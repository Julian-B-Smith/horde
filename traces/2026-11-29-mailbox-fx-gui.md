# mailbox-fx-gui — six visitor files committed; twelve horde-tree headers name their answers

Origin: horde (HYPERSAW) lead session, 2026-11-29, the FX-module GUI mailbox sweep (the human: "Check each FX module
for briefs regarding the GUI"); executed by the implementer on the lead's brief, fix round 1.

- **Queue item:** unqueued for now. The lead writes B721 (the GUI hand-over) and B722 (the lead's mailbox items) and
  the dated notes on B619, B702, B703 and B712 itself, as the last commit on this PR. A subagent never edits
  ROADMAP.md (CLAUDE.md:37-38, `.claude/agents/implementer.md:22`), so the first dispatch stopped there, and this round
  leaves the rows out.
- **Why:** horde's root checkout held six visitor files filed 2026-11-24 to 11-27, untracked. Committing a filed brief
  is a resident act. Twelve horde-tree files still had a `ball:` that said a move was owed, though the tree held the
  answer. A resident fixes only its own tree's frontmatter (INTEGRATIONS §3: the resident owns frontmatter, the body is
  the sender's).
- **What changed:**
  - `997d9ed5`: the six files, byte-identical to the root checkout's copies (`cmp` on each). Their bodies and
    frontmatter are untouched:
    - `integrations/bulwark/notice-state-budgets-landed.md` (seq 37)
    - `integrations/kiln/notice-cap-and-header-on-main.md` (seq 13)
    - `integrations/maw/notice-d099-macro-binds-pad.md` (seq 45)
    - `integrations/maw/notice-reset-history-free.md` (seq 52)
    - `integrations/maw/response-pad-blob-v2.md` (seq 49)
    - `integrations/scape/response-state-budgets-ruled.md` (seq 11)
  - The seq 45 collision with `integrations/maw/ack-d076-modify-law.md` (also seq 45) is left as filed.
  - `7d66eb20`: frontmatter only, on twelve files. Each gets `ball: none` and `answered_by: <answer id (seq, path)>`;
    `status:` and the bodies are unchanged.
    - maw: brief-xy-pad, brief-lab-sync, notice-lab-prototype, brief-fixed-controls, brief-pad-macros,
      response-state-budgets
    - scape: notice-m2-classes
    - echo: brief-fixed-row-modes, response-fixed-row-modes
    - bulwark: response-state-budgets, notice-state-budgets-ruled
    - weir: notice-ring

    Before each edit, the answer file's own `in-reply-to:` was read and found to name the file it answers.
  - The siblings' trees are untouched. Four answers are drafted outside the repo for the lead to file: echo-005 (seq 5),
    Bulwark fx-glass (seq 5), Maw maw-fxc-consumer (seq 53) and Maw shriek-gui-lab (seq 54).
- **Evidence consulted:**
  - The sweep: synthesis plus completeness critic. Where they disagree, the critic's corrections hold: six visitor
    files, not five.
  - `integrations/` at horde origin/main 9663b49f.
  - Each answer file's frontmatter, in horde's tree and in Maw's, Scape's, Weir's and Bulwark's trees.
  - INTEGRATIONS §3 (the ball, `seq:`, the mailbox exception).
  - Echo's `integrations/README.md` (a response lives beside the brief it answers).
- **Alternatives rejected:**
  - Setting a terminal `status:` on the answered files. The brief allowed `answered_by` and `ball` only, and a
    lifecycle change is the thread's to make.
  - Editing headers in the siblings' trees. Those belong to their residents.
- **Verify:** `nice -n 10 ./verify fast` at 7d66eb20 (1-min load 8.54 before the run): exit 0;
  `.harness/last-verify.json` git `7d66eb20`. Three gates were skipped in this worktree:
  - `sluice_hold`: no local/sluice link.
  - `license_audit` and `choc_patch`: libs/ submodules not checked out.

  `mailbox_delivery` printed "no sibling mailbox checked out — SKIPPED". The trace commit is re-verified after it lands
  (see the hand-back).
- **Open questions:**
  - The rows B721 and B722 and the four dated notes are the lead's to write.
  - Two questions wait on the human: Mangle's Q1 (the scope audio tap, a change to RS-4.7), and the order in which the
    GUI session reviews the glass revisions.
  - Whether `answered_by` should become a field the mailbox scans read. No scan reads it today. It is a plain pointer
    for a reader.
