# TA rock features that rested on a rock or beside a building are dropped

Area: maps (TA converter)
Where: `maps/tools/ta_to_source.py` (`carried_features`)

`carried_features` drops a feature unless some face sample lies within 1 m of the terrain, of a box structure's z-span on the same vertical line, or of a kept feature's block. On `ta_drydock` this drops rock 215 (over the hull, which is still voxel, ISSUE 26-11-23-07) and cliff 209 (centre about (-79, 89, 105) m, at least 10 m over the terrain). Its nearest box is one small building block 0.23 m beside its nearest sample. That is inside the 0.5 m face snap of the building fit, so 209 most likely leaned against that building in TA. The drum-shaped building it hid on the mesa flank now shows and may look unsupported from below (scene viewer, world frame, `--at 300 --camera-at 220000,-120000,130000 --look-at 0,0,80000`, pixels about 395-470, 320-355).
Two more limits of the same rule:
- The samples are a 5 x 5 lattice per face, so a small contact between samples on a large block is missed.
- A rock resting on another rock is not carried when the lower rock's 90 % cover misses its underside.

Done when the contact test accepts a horizontal tolerance of at least the fit's face snap (or rock-on-rock support is built), and 209 and 215 either come back seated or a shot shows nothing they touched.
