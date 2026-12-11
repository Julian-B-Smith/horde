# fx-board-demo — the job demo's FX routing card becomes the GUI-80 board, over the live model

- **Queue item:** unqueued: GUI-session dispatch (job-demo worktree), the human 2026-12-10, "the new FX routing is pretty much ready to wire in and test out"; ruling GUI-80 and A1-A2 (DECISIONS.md).
- **Why:** the demo's routing card drew GUI 3's ladder; GUI-80 rules a board. The lab's board code is made reusable (`docs/design/demo/fx-board.js`) and edits the shell's own `fxModel` in place, so `routeGraph` hears every edit.
- **Evidence consulted:** `## GUI-80` in DECISIONS.md; `docs/design/fx-board-lab.html`; `docs/design/demo/page.py`, `demo-host.js` (routeGraph, quantumNow); `docs/design/gui3.html` fxGraph/fxRack; `arp-face/bundle.js` FxWires/FxRouting.
- **Alternatives rejected:** copying the lab's script into page.py as a string (duplicated, unrunnable in node); a mini pad in the demo (the morph is the pad); changing presets' routing or defaulting modules off (out of scope, GUI-80 leaves the migration to the lead).
- **Verify:** `node --check` on fx-board.js and demo-host.js; page.py parses; page assembles; `HordeFxBoard.selfCheck()` 26 green in node (vm) over the demo's 9-module node set and in headless Chrome on the built page; wire drag, loop refusal, bank return and matrix toggle driven by events in Chrome. `./verify fast` not run (brief's target was the checks above).
- **Open questions:** the demo's Stepped law is read as Blend; the board's quantum draw is its own seeded stream, not the engine's pick; the matrix does not loop-check (healAll only).
