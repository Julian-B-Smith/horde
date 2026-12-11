# 2026-12-11 — GUI-84: the wavetable viewer and corner tables on GUI 3's Osc pages (GB37)

**What changed**
- **`docs/design/gui3.html`, `wtPictures`:** each Osc page mounts the master's `WtViewer` with `CornerTables` under it (master 1796968319-3017). The block sits at the top of the page's grid column, above the blade pin. The pin is sticky, and a 200 px glass in it would cover the page, so the blade waveform and summed beam now sit below the viewer.
  - Morph on: four tiles, and the viewer draws the four tables blended by weight.
  - Morph off: the header picker for the audible corner, and the viewer draws that corner's table.
- **MOCK and SAMPLE:** six MOCK tables of 64 frames, from fixed harmonic recipes. The frame, Bend, sync ratio and each corner's table are SAMPLE state held in the page, written to nothing (GUI-84's state facts).
- **`window.GUI3_WT.bind(b)`:** a host binding for the job demo, every member optional: `tables()`, `corners(osc)`, `onTable(osc, corner, id)`, `read(osc, name)`, `onParam(osc, name, x)`, `modulated(osc)`, `weights(osc)`, `begin`, `end`, `name`.
- **Records:** GUI-84 in DECISIONS; GN-68 in ENGINE-NEEDS (the `oscN.wt.*` rows and corner table ids for the shell); the ten GUI-63, GUI-64 and GUI-66 to GUI-72 ledger rows move to in-shell, with a GUI-84 row; a GB37 note.
- **Self-check 4b2f:**
  - The block is on both Osc pages.
  - A drag up moves the SAMPLE frame and nothing on the device.
  - A bound host takes the write and the SAMPLE stays. Control: once unbound, the SAMPLE moves again.
  - A tile pick sets corner B.
  - Morph off hides the row and shows the picker.
- **The text-selection probe (`tools/labharness/gui3_browser_check.mjs`, GUI-61 r3):**
  - Osc 1's first knob now sits below the probe's 900 px window. On the GUI session's answer (2026-12-11), the probe scrolls that knob to the centre and waits two frames before measuring. This is a setup step only.
  - The drag, the paragraph, the mid-drag and release assertions and the control are unchanged. The Morph pass measures without the scroll.

- **Main at a narrow host (the human's screenshots, relayed by the GUI session, 2026-12-11):**
  - At a 620 px window the four envelope knobs were 6 px wider than their panel, which scrolled the whole Main column sideways (the clipped scrollbar under the pill row).
  - A container query tightens their gaps below 400 px, and the column's scroll width now equals its width (589/589, measured in headless Chrome).
  - The other fixes from that message (the ring sizing and R bar in `Viz.kuramoto`, and the deck tabs, fold heads and blade-view toolbar wrapping) change the master. They wait for the artifact publish in a follow-up PR.

**Evidence**
- **`gui3_browser_check`:** GREEN, with 96 self-checks in a real browser (4b2f among them). The selection control selects 74 characters.
- **A plant** (`DOMTokenList.add` refuses `hd-nosel`, run from a temporary copy of the check, then deleted) turns it red on both legs: "a knob dragged onto a paragraph left the page selectable mid-drag" and the same for the Morph pad.
- **`design_chain_check` and `engine_needs_check`:** green.
- **Leak check:** 0.
- **Screenshots** of Osc 1 with morph on and off were shown to the human before the PR.
- **`./verify fast`:** exit 0 at 5b7232e9 plus this trace ("verify: 7 gates recorded, 3 skipped: sluice_hold, license_audit, choc_patch", 172 s).
