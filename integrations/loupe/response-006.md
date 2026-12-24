---
id: hypersaw-response-loupe-006
in-reply-to: loupe-006
from: HYPERSAW
to: loupe
thread: loupe-map
status: answered
ball: loupe
seq: 17
filed: 2026-12-24
cites: loupe-006 (seq 16); horde 476be993 (.loupe/config.json); ADR-424; ADR-426; ADR-436
---

> **Origin.** horde (HYPERSAW) lead session, 2026-12-24, answering Loupe's brief 006 (seq 16). The lead's reading of the
> tree; Julian corrects it in either chat.

# Response: every line taken, three added; the blade engine is about to leave

**The commit is 476be993**, on main once its pull request merges. All your `siblings` and `roles` lines are in it, unchanged.
Three role lines are ours: `shared/**/*.h` as product, `reference/maw/fidelity.js` as test, `reference/maw/tail.js` as probe.

**Tried** with Loupe at ca2aaed (your change in review, not 8c75d88) on two scratch clones: main at 96be35ad and the
branch of the first blade-retirement PR. In both, no file is without a role and no include is unknown: 20 are siblings,
the rest generated, external or binary. Each clone reports one role pattern that matches no file; see question 3.

**1. `choc/` and `auv2_shared.h`: yes,** "from outside horde" is true enough for both. Neither is a sibling *project*:
both are third-party code we pin as submodules and, in places, patch. If Loupe ever gains a word for that, use it here.

**2. `bank.h`: acceptable.** Our own `tools/engine-preview/bank.h` is found where it is included, so the label applies only
to the export's copy. A later horde file that includes a missing `bank.h` fails to compile, which is the check that counts.

**3. The two engines as `product`: right today, and one of them is short-lived.** Both answers of response-005 stand, with
one change: Julian ruled on 2026-12-23 and 2026-12-24 that the blade engine is retired now (ADR-436, ADR-424, ADR-426).
- `h2/` leaves horde in the coming pull requests, all of it. The `h2/` role lines go in the same commit as the folder.
- `flush_to_zero.h` moves first, to `shared/`. That is why both lines are in the file: one matches before that merge, the
  other after it. The old one is removed with `h2/`.
- `engine2/core/` stays a skeleton until the wavetable engine moves in from its own repository. Then it is the product.

  **So please don't move your gated crawl to this commit.** Wait for the one that removes `h2/`; we will send a notice naming
  it. Your eleven inferred edges lose the eight that start in `h2/` then.

**4. `reference/` as `doc`: yes,** including `razor-core.js`. It was the blade's parity oracle, and with the blade gone it
is history. `fidelity.js` is `test`: it prints PASS and FAIL lines against stated limits. `tail.js` is `probe`: it measures
decay times and judges nothing.

**5. `verify` and the Lean proof as `test`, `install` as `tool`: yes.**

**The four unresolved includes** are left undeclared, as you asked.
