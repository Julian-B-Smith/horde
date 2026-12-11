# 2026-12-10 — The wavetable viewer and the corner tables reach the design master (GUI-63, GUI-64, GUI-66 to GUI-72; GB37)

**What changed.**
- **The master (`1796968319-3017`, published 2026-12-11 before this PR's merge, per the GUI-75 and GUI-76 precedent)** gains three pieces, appended to `components/bundle.js` and `bundle.css`, with typings, READMEs and previews:
  - **`WtViews`**, the painter alone: the six views (Stack, Ridges, Turntable, Sonogram, Rings, Swarm), the dashed selected frame against the modulated beam, and GUI-69's frame rail.
  - **`WtViewer`**, the Osc page's viewer: the six-pip switch, the XY drag with GUI-72's six slots and their defaults, 150 px up and down and 420 px sideways, Command fine, Option over Shift, the Sonogram's swap, one undo step a gesture, the arrow keys, GUI-67's double-click (Bend to 0), the readout ("FRAME 5.0 → 8.2"), and the legend pill that opens the mapping.
  - **`CornerTables`**, the row of four corner tiles (chip, table menu, weight, small glass in the viewer's view, frame strength by weight), with morph on; with morph off no tiles but a table picker for the lead picture's header (GUI-63: morph off shows one table); and the table menu (pictures and names, the corner's own marked, "Put corner X's table in all four corners").
  - The master README names them.
- **Every count comes from the frames handed in**, never 16: ADR-421 A7 (horde#1562, not merged) moves tables to 64 frames. Above 16 frames the rail ticks every ⌈n / 16⌉ frames.
- **Vendored** `docs/design/arp-face/` at that version.
- **Records:** the ledger rows for GUI-63, GUI-64, GUI-66 to GUI-72 (GUI-67's double-click row only) move to vendored; `master_versions`; the arp-face provenance row.

**Why.** The human, 2026-12-10, on the job demo's tiles: "add this new selector to the actual osc pages … bring in the full interface from the wavetable lab, with the multiple views and the draggable frame scrubber", answered "Through GUI 3 now". The chain (ADR-316) needs the master first.

**Departures and readings (in the READMEs, open to the human):**
- **Pips, and per-machine storage** of the view and mapping (`hd.wtviewer`), as the lab and BladeView do: GUI-66 and GUI-72 leave both open.
- **A tile draws the beam only, no dashed selected frame:** GUI-69's reading ("the marks are drawn on the viewer only").
- **The tile's frame strength** follows the job demo (a quarter at weight 0, full from about 60 %), on top of GUI-64's brightening glass.
- **The menu's all-four button shows only with morph on.** With morph off the header picker edits the audible corner, and copying it to all four is a morph-on act. The brief asked for one tile with morph off; that came from GUI-78 A8, which is unmerged and demo-only, and GUI-63 rules no corner tables with morph off, so the master follows GUI-63.
- **Swarm's members** read a mock spread until GN-59, as the lab's do, and say so on the glass.

**Evidence.**
- Headless Chrome renders of both previews and of all six views at 64 frames.
- **An interaction probe** (synthetic pointer and key events on the vendored code): 75 px up moves Frame half its range; a grab with no motion writes nothing; Shift 42 px sideways moves the sync ratio 0.1; Option and Shift together move Bend, not sync; plain sideways writes nothing; Command 60 px up moves 0.1; a drag writes begin, write, end; a double-click returns Bend to 0 in one step and writes nothing at 0; in the Sonogram 3 cells sideways is 3 frames and up moves nothing; the legend reads "↕ Frame ⇧↔ Sync ratio ⌥↔ Bend" (↔ Frame in the Sonogram); the map box has six rows, an inverted Asym on plain sideways moves it the other way, and Default restores the legend; a menu pick writes one corner in one step, all-four writes only the three that differ in one step, Escape closes, morph off hides the row and shows the picker, which opens on the audible corner with no all-four button and writes that corner; the menu closes when morph changes; a one-frame table draws in every view; 64-frame tables render in all six views.
- **An independent Opus critic** read the code against the rulings: it found the morph-off conflict with GUI-63 (fixed by the header picker), the Sonogram's legend under GUI-72, Escape lost after a map-box edit, NaN on a one-frame table, the all-four button surviving a morph change, a fallback of 16 frames, and a double-click jiggle writing a step; all fixed and re-probed.
- **`design_chain_check`** and **`./verify fast`**: `design_chain_check`: master 203 files at 1796968319-3017 match VERSION, all 32 plants fired. `./verify fast` on the branch merged with main (`8a0a9167`): exit 0, 7 gates recorded, 3 skipped (sluice_hold, license_audit, choc_patch). The first run caught a load-time `document` listener in CornerTables that the GUI 3 seam check's stand-in document cannot take; the listeners now install on the first menu open (republished as 1796968319-3017; the first publish, 1796967756-fd38, is superseded). The ledger was rebuilt from main's reworked copy with only this PR's ten rows and master version changed.

**Engine and FX device.** Engine: GN-57 and GN-60, unchanged; the drag writes the oscillator's own `wt.` rows. FX device: none, it has no oscillators.

**Open.**
- The shell's Osc pages mount these next (the second PR). GUI 3's parameter table has no `oscN.wt.` rows yet (they arrive with the spec round that retires the blades); how the shell mounts them meanwhile is asked.
- The readings above are the human's to confirm.
