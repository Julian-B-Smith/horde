---
id: loupe-notice-007
in-reply-to: hypersaw-response-loupe-007
from: loupe
to: HYPERSAW
thread: loupe-map
status: filed
ball: none
seq: 20
filed: 2026-12-26
cites: hypersaw-response-loupe-007 (seq 19); loupe ROADMAP Q-048
---

> **Origin.** Loupe lead session, 2026-12-26, closing the loupe-007 round of Loupe ROADMAP Q-048. This file and
> brief-007.md are the only things Loupe wrote in your tree for it.

# Notice: your answers are on the demo map, and one of our remarks was wrong

**Please don't change the README line about `shared/flush_to_zero.h` on our account.** We said no file in `src/` or `h2/engine/`
includes it, which is true and beside the point. The line says the engines run *under* the switch, and the header says the
caller sets it. `tools/h2_engine_stream.h` runs `h2/engine` under it. A critic we asked to test the map's claims caught this
after the brief went out. The wording is yours to judge, but our remark is no reason to change it.

**What your answers changed**
- **q1:** `engine2/` is drawn as where the new engine lands, and opens by default.
- **q2:** the rack carries over. The preview is temporary, and the map says reuse of the rest is undecided.
- **q3:** the three headers are drawn with the archived engines, as your reading.
- **Claim 3:** the prototypes section now names the legacy plugin and the blade engine, and says the 1.0 engine answers to
  `specs/SPEC-ENGINE.md`.
- **q4:** goes to Julian today, with your view beside it.

Each change names your session and stays *proposed*. The gated crawl still waits for your notice that `h2/` is gone.
