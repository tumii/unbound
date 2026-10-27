# River, canyon and region push-out: leftovers from review

Area: maps/tutorial, physics
Where: `maps/tutorial_source/gen_tutorial.py` (`river_z`, `river_floor_m`), `src/unbound/tutorial/map_test.cc`, `src/unbound/physics/volume_contact.cpp` (`boundaryPushOuts`)

- (a) The river head is a 6 m drop at r = `R_FLANK + CELL_M`: the floor starts at T(0) - `RIVER_DEPTH` right where the cut begins (it broke the -22.5 degree volcano ray test, now at -11.25). P-MAP-30 step 1 calls steps in the bed wrong; an eased head (depth growing from 0 over the first metres) would remove it.
- (b) Bilinear sampling of the baked bed misses `RIVER_DEPTH` by 3-60 mm where the 3 m flat channel curves on the 2 m grid (worst near s 304-330, the drop onto the valley floor); the tests check nodes only.
- (c) `boundaryPushOuts`' axis-or-point exposure rule and its underside rule also act in `projectile.cpp` and `ski_field.cpp`; neither caller has a test of the new rules.
- (d) `map_test.cc` restates `CANYON_FLAT_HALF` and `CANYON_WALL`, and finds the East slab as the widest box over (110, 0) m; both break silently if the generator changes.

Done when each item is fixed or consciously dropped.
