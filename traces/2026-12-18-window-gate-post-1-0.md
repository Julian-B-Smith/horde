# 2026-12-18 — B754: the Window Gate on the post-1.0 list (ADR-434)

- **Queue item:** ROADMAP B754 (ADR-434). Records only: nothing is built.
- **Why:** The human dropped a spec, "Window Gate for HORDE's noise→sub route", at the repo root on 2026-12-17 and
  asked for a review. The lead's review recommended the post-1.0 list, because horde's only noise→sub route is Erode,
  which modulates the sub's read point and never mixes (SN-14), and because ADR-190's freeze stands. The human,
  2026-12-18: "post-1.0 list for the window gate".
- **What changed:**
  - `DECISIONS.md`: ADR-434 (context, the ruling verbatim, what it means, the readings R1 to R3, what was rejected).
  - `docs/PARKED.md`: entry 28, the Erode window, with the review's confirmed findings as the revisit's checklist.
  - `ROADMAP.md`: B754, PARKED, after B752 (B753 is the open Lean-proof PR's).
  - `docs/design/design-ledger.json`: ADR-434's `not_design` entry, after ADR-432's.
  - This trace.
- **Not tracked:** the spec and the lead's review are copied to `local/proposals/window-gate/` (gitignored); the
  spec links its bench, a claude.ai artifact. Both name a commercial device (ADR-219 A2). The originals at the repo root are the human's and
  are left where they are.
- **Evidence consulted:**
  - The lead's review: workflow wf_c7515934-1f1, three Opus reviewers (fit, maths and DSP, horde's rules), each with
    an adversarial verifier, read at `origin/main` 9df3df54.
  - Re-checked here at `origin/main` 0641f548: `specs/SPEC-ENGINE.md` the `erode` row :374, ED-1 :498, SN-14 :682;
    DECISIONS.md ADR-190 :6822, ADR-219 A2 :8085, ADR-246 :8586, ADR-421 :14435; `docs/PARKED.md` entries 20 and 27.
  - The next free numbers: ADR-433 and B753 are taken by the open PR #1592 (`lean-proof-gate`), so this takes ADR-434
    and B754.
- **Did not fit / left open:**
  - The review's second question (extend the bench first) was not answered; B754 keeps it open, and the lead does not
    start it (ADR-434 R1).
