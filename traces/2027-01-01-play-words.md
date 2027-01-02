# 2027-01-01: the 1.0 page after the joined build's review

**What changed**
- **A drag is one touch to the host on every row it writes** (GUI-100 A2): `D.begin` takes a list of rows and `D.padTouch` holds the Morph pad's two axes. Used by an effect's pad, the three Morph pads, the envelope, the phase ring and the wavetable viewer.
- **`gui3_seam_check`:** a `touches` test with five plants. **`gui3_browser_check`:** real drags on three pads, counting begins and ends, with the touches withheld as the control.

- **Plain words on the 1.0 page** (GUI-100 A3): `docs/design/gui3/play-words.js`, a sentence for every control and section, with the notices and the shared components' wording. Ring, what an envelope's Velocity leaves alone and High quality's cost are said; Pulse is left out of the sub's Wave choices until a sound uses it.
- **Corrections** (GUI-100 A4): the lead checked every sentence against the code, and 28 entries changed. The morph step's Division menu is filtered by its Triplets and Dotted; Spread and Distance are hidden when idle (GUI-21); the limiter's Volume follows the rack's law. The browser check covers the menu and the Volume, each with a control.
- **Rows the 1.0 engine hasn't got** are never sent. `gui3_seam_check` has a `gone` test with two plants.
- **`gui3_browser_check`:** hovers every control and section on every page and refuses silence, clause numbers, row keys and lab words; reads the Wave choices and the cost. Its control withholds each. Its load-notice test now expects the plain notice for a missing effect.

**Why:** the lead's review of the joined build (its page needs, section 8, items 5 to 9 and 12): every step of a pad drag reached the host as a touch of its own, and the page's text was written for its developers.

**Evidence**
- **Headless Chrome on a stand-in host:** each of those drags sent one begin and one end a row; a click on a corner's pin sent none.
- **The plug-in's source:** it ignores a gesture on `morph.x` and `morph.y` and brackets each position itself, and its undo drops a step in which only the pad moved. So the Morph pad needed GN-71 too, which the lead has since built (4212990b).
- **The sentences' sources:** the engine's spec for its own controls, and each effect's own manual, manifest or source for its.
- **The limiter's Volume:** `tools/rack/slot_table.cpp` reads `io-cut` as a straight range, and `bridge_core.cpp` and `rack.cpp` take the page's value as it is. Read from the source, not heard.
- **Green on the final files:** `gui3_browser_check`, `gui3_seam_check` (53 tests), `gen_gui3_controls --check` and the record checks.
- **Not checked:** the page in the plug-in or a host, any sound, and `./verify`.
