# 2026-12-07 — Spec round 70 (ADR-421 A6), the clean room after the blades (ADR-422), the FX glass answers (ADR-423)

**What changed.**
- `specs/SPEC-WAVETABLE.md` WT-47: a this-frame capture counts as declaring one frame and is exempt from the
  frames-differ refusal (ruling 35).
- `docs/wavetable/CONTRACT.md` §3.4: loading a patch preset that embeds an imported table the user library lacks
  writes it to the library (ruling 36); library files and table presets keep each closure recipe's `name`, the id
  unchanged (ruling 37); the section's header marks which sentences are the human's.
- DECISIONS.md gains ADR-421 A6 (rulings 35 to 37), ADR-422 (the clean room keeps its plan and drops its blade-only
  queue items) and ADR-423 (the lead answers the open FX glass questions, marked open).
- ROADMAP: notes on B728, B721, B722, B724; B714's stale 2026-11-30 clause corrected by a dated note (ADR-421 A1
  ruling 9); new row B731.
No code changes.

**Why.** The human ruled five polls on 2026-12-07, each the recommended option: the S6 conflicts O-1, O-3 and O-7
(rulings 35 to 37); the clean room's future after the SCALPEL blades were set aside ("Keep plan, prune now"); and who
answers the FX modules' open glass questions ("Lead answers, marked open").

**Evidence consulted.**
- The S6 preparation drafts' open list (O-1, O-3, O-7) and spec round 70's change list, checked by a scope critic and
  a minimality critic (the lead's scratch, not committed).
- The clean-room decision memo and its three read-only maps at cleanroom-engine `39f8951`, cleanroom-tests `d176328`
  and horde `dfc62d82`, each checked by a separate adversarial reader (scratch, not committed; ADR-422 cites them as
  such).
- The four glass answers as filed in the modules' trees: Weir seq 16 (weir#25), Kiln seq 4 (kiln#24), Mangle seq 4
  (Mangle#22), Echo seq 4 (Echo#51).

**Not done here.** The clean-room `ANSWERS.md` queue notes (B731 acceptance 1) are local commits in those repos, pushed
by the human. The two snags of ADR-422 go to the human before S7 opens (B731 acceptance 2).

**Verify.** `./verify fast` on this branch after the final edit: exit 0 (the first run was red on design_chain coverage for ADR-422 and ADR-423; each gained a `not_design` entry in `docs/design/design-ledger.json`, as ADR-415 to ADR-421 have).
