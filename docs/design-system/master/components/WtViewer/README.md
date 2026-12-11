# Wavetable viewer

The Osc page's lead glass (GUI-62): the table an oscillator reads, in one of six views, and an XY you drag to write the oscillator's rows (GUI-66, on BladeView's pattern, GUI-30). It carries GUI-66, GUI-67's double-click, GUI-68, GUI-69, GUI-70, GUI-71 and GUI-72.

`Horde.WtViewer(el, { name, height, rows, read, write, begin, end, value, frame, bend, home, keys })`, then `frame(d)` each paint, with `d = { frames, f, sel, phase, t, spread }`. `Horde.WtViews` is the painter alone: `paint(canvas, view, d)` and `rail(…)`, shared with the corner tiles.

**The frames.** `frames` is the table's cycles, one per frame, as many as the table has. Nothing assumes 16, and a one-frame table draws: ADR-421 A7 moves tables to 64 frames, and every view, the rail and the drag read the count from `frames.length`. `sel` is the selected frame (the oscillator's frame row) and `f` the modulated frame (what is read and heard, GN-60), both as frame indices, fractional between frames.

**Six views (GUI-72: all six stay, for now).** Stack, Ridges, Turntable, Sonogram, Rings and Swarm, chosen by six pips at the glass's top left with the view's short name beside them.
- **Stack:** the frames as phosphor traces, back to front, the read frame a beam.
- **Ridges:** the frames as solid ridges, nearer ones hiding farther ones.
- **Turntable:** a wire mesh that turns slowly on its stand (still under reduced motion: pass `t` 0).
- **Sonogram:** frames left to right, harmonics bottom to top, level in the spectrum's sunset colours; the read cycle under the cells.
- **Rings:** each frame a ring, the first inside.
- **Swarm:** seven members reading the frame spread, their sum on top. The spread is a MOCK until GN-59.

In Stack, Ridges and Turntable a later frame sits higher, so dragging up moves the beam up (GUI-70).

**The frame marks (GUI-69, GUI-71: both kept).**
- The modulated frame is the beam in `scr-value`. The selected frame is dashed in `scr-meter` at its own place in each view (a frame, a ridge, a slice, a bracket, a ring, a cycle), shown only while the two differ. The Sonogram's modulated bracket is `scr-value`, so meter always means the selected frame.
- **The frame rail** on the right edge, up for later frames: a hollow ring at the selected frame, a dot at the modulated one, a line between while they differ, and both numbers. In the Sonogram it lies under the cells (GUI-70). Every frame gets a tick up to 16 frames; past that, every ⌈n / 16⌉ frames, so 64 frames stay legible.
- **The readout** at the top right names each mapped row once: "FRAME 5.0 → 8.2" while the frames differ, "FRAME 5.0" when they meet. During a drag it shows only what is moving, in `scr-physics`.

**The drag (GUI-66, GUI-68, GUI-69, GUI-70, GUI-72).**
- **Relative:** a grab moves nothing, and nothing is written until the pointer leaves a 3 px dead zone, so a double-click's jiggle cannot add a step.
- **Six slots:** up and down and sideways, each plain, with Shift and with Option. Each is any of `rows` or Nothing, with an invert. Defaults: up and down Frame (plain and with either button, GUI-72 A1); plain sideways Nothing; Shift + sideways the sync ratio; Option + sideways Bend.
- **Option outranks Shift** when both are held (GUI-68's reading). **Command** is the fine key, a quarter as far, never a slot.
- **Range:** up and down crosses a row's range in 150 px (GUI-69), sideways in 420 px.
- **The Sonogram (GUI-70):** plain sideways feeds the up-and-down slot (Frame by default), one to one with the cells, so the bracket stays under the pointer; up and down feeds the plain sideways slot. Only the plain pair swaps, and the legend shows ↔ beside Frame.
- **Two slots on one row add up.** Each row moves once per pointer move, by the sum of its slots.
- **Undo:** one step a gesture that changed something: `begin()` on the first write, `end()` on release. A grab with no motion, or a drag whose slots map Nothing, writes nothing and makes no step.
- **Keys** (in keyboard mode, the glass focused): the arrows step the slots as the drag does, 2 % a press, Command 0.5 %; Shift or Option picks that button's slot; the Sonogram swaps the plain pair. One undo step a press.
- **Double-click (GUI-67):** Bend back to 0 (`home(bend)`), whatever the mapping, one undo step; at 0 it writes nothing.

**The legend pill** at the bottom right lists each slot that maps something, a button's slot only where it differs from the plain slot of its direction (GUI-72), so by default it reads "↕ Frame ⇧↔ Sync ratio ⌥↔ Bend". In the Sonogram the plain slot that feeds a direction is the swapped one, so there Shift and Option + up and down, which still move the frame, are listed (a reading of GUI-72 with GUI-70). A click opens the mapping: six rows, each a select and an invert, and Default. Escape closes it, and an edit keeps the focus where it was.

**Storage.** The view and the mapping are one for every viewer, remembered per machine (`hd.wtviewer`), never saved with a patch.

**Placeholders (open in GUI-66 and GUI-72, the lab's readings shipped until ruled):**
- pips rather than the view's name in the switch;
- per-machine storage of the view and mapping, as BladeView's.

**State (GUI-27).** The drag, the keys and the double-click write ordinary rows through the host's writers, one undo step a gesture. The view and the mapping persist per machine, outside the patch.

**Engine.** GN-57 (the frames the oscillator reads), GN-60 (the modulated frame). The drag writes the oscillator's own `wt.` rows: no engine need.

**Voice-bound or audio-capable** Voice-bound.

**Screens** drawn only with the six screen roles, through `Viz.kit`, so it follows the Screen scheme; glow is a wider underlay stroke, scanlines at the scheme's strength.

**Cost** the Sonogram's harmonics are computed once per frames array and cached, so a still table costs nothing after its first draw.

**OFF** `Viz.off(canvas, off)` over it while the oscillator is off (ADR-105 A2).

**Sources** `docs/design/wavetable-page-lab.html`: `LOOKS`, `frameRail`, `ghost`, `readout`, `viewer`, `mapBox` (GUI-66 to GUI-72).

**Not copied** the lab's output scope and harmonics glass (GUI-67's output scope is its own component, GN-59), its Frame mark bench pills (GUI-71 closed them), and its mock warp.

The preview draws SAMPLE tables generated in the preview (seeded, deterministic), never the engine.
