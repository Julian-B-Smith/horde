# 2027-01-01: the 1.0 page after the joined build's review

**What changed**
- **A drag is one touch to the host on every row it writes** (GUI-100 A2): `D.begin` takes a list of rows and `D.padTouch` holds the Morph pad's two axes. Used by an effect's pad, the three Morph pads, the envelope, the phase ring and the wavetable viewer.
- **`gui3_seam_check`:** a `touches` test with five plants. **`gui3_browser_check`:** real drags on three pads, counting begins and ends, with the touches withheld as the control.

**Why:** the lead's review of the joined build (its page needs, section 8 item 5): every step of a pad drag reached the host as a touch of its own.

**Evidence**
- **Headless Chrome on a stand-in host:** each of those drags sent one begin and one end a row; a click on a corner's pin sent none.
- **The plug-in's source:** it ignores a gesture on `morph.x` and `morph.y` and brackets each position itself, and its undo drops a step in which only the pad moved. So the Morph pad needs GN-71 too.
- **Not checked:** the page in the plug-in or a host, any sound, and `./verify`.
