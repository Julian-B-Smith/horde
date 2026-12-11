# Corner tables

An oscillator's four corner tables as one row of four tiles under the wavetable viewer (GUI-64), and the table menu each opens. It carries GUI-63 and GUI-64. The menu is drawn as the job demo draws its own (demo only, not a ruling for the plug-in).

`Horde.CornerTables(el, { name, height, tables, corners, weights, morph, pick, begin, end })` returns `{ el, picker, frame, close, isOpen }`. Call `frame(f, { phase, t })` each paint, `f` the read (modulated) frame index. The host puts `picker` in the lead picture's header.

**Morph on (GUI-64):** four tiles, A to D. Each tile has:
- its frame in the corner's colour, as strong as the corner's weight in what you hear (a quarter strength at weight 0, full from about 60 %);
- a header with the corner's chip, its table's name (the menu, ▾) and its weight at the puck;
- a small glass drawing its table in the viewer's view, the read frame lit as the beam, the ground laid over it by how little the corner counts, so the corners near the puck glow, and the corner's letter in the glass's own ink (screens.md).

**Morph off (GUI-63):** no corner tables show; the row hides. `picker`, a button with the table's name and ▾ in the audible corner's colour, sits in the lead picture's header and opens the same menu for the audible corner (`morph().audible`, else the heaviest corner): as every control writes the audible corner while morph is off (GUI-63's reading).

**The menu.** A click on a tile, or on the picker, opens it: every table as a picture (a small Stack) and a name, the corner's own marked ✓. A pick writes that corner's table (`pick(corner, id)`), one undo step; a pick of the table it already has writes nothing. With morph on, "Put corner X's table in all four corners" writes the same table into every corner that differs, as one undo step. The menu closes when morph turns on or off. The arrow keys move through the cards; Escape or a click outside closes it, and focus returns to the tile.

**Frames.** A tile reads its table's frame count from its frames, never 16 (ADR-421 A7 moves tables to 64). GUI-69's frame marks are the viewer's alone (its reading): a tile draws the beam at the read frame, never the dashed selected frame.

**State (GUI-27).** None new: each tile shows and edits its corner's `oscN.wt.table` (WT-51, a corner value, not a host parameter) through the host's writer. Opening and closing the menu is no edit.

**Engine.** GN-57's corner half: each corner's table frames, needed only while morph is on.

**Voice-bound or audio-capable** Voice-bound.

**Screens** the glass draws through `WtViews`, with the six screen roles only.

**Sources** `docs/design/wavetable-page-lab.html` `cornerTile`, `drawCornerGlass` and `picker`; the job demo's `tableTiles`, `openTableMenu` (demo only).

The preview draws SAMPLE tables generated in the preview (seeded, deterministic), never the engine.
