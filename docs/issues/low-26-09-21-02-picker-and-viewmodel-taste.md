# Fix 3D picker zone fill and visual taste leftovers

Area: render-3d
Where: 3D map picker spawn-zone rendering; beam trail; rail pips; viewmodels; rolling_hills and cave top views

Map picker and miscellaneous taste items. Done when each item below is fixed or decided.

- [ ] (a) [3D map picker spawn-zone rendering] Spawn-zone fills in the 3D picker are opaque and hide relief and structure lines under them. A translucent tint would let the landing ground read.
- [ ] (b) [beam trail; rail pips; viewmodels; rolling_hills and cave top views] Taste items: the beam trail does not fade over 200 ms; rail pips sit close to the Health bar's green; the rail viewmodel is a featureless capsule; the impaler viewmodel reads as a tangle of bars overlapping the minimap panel; pistol/shotgun viewmodel overlaps the key-hint panel; `rolling_hills` reads as an egg-carton from above with magenta dashed lines; `cave` is blown out from above with a yellow-olive line on the top and left edge only.
