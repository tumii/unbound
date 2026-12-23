# Skatepark generator and test leftovers

Area: maps, world
Where: maps/ubd_skatepark_source/gen_skatepark.py, src/unbound/world/skatepark_map_test.cc

- [ ] (a) Region cost per column: each stadium C polygon has several hundred vertices (fewer since the map shrank), and its bounding box covers half the map, so `solidIntervals` tests about 860 vertices (plus the canyon polygon) for every column; boundary queries skip most of them. The map-edge sides are also densified every 4 m, which only the cave sides need. Unmeasured; a watch item.
- [ ] (b) Tests: the 0.25 m shell-clearance tolerance of `StartPipesOuterShellsClearTheUpperTerrain` is looser than the generator's 0.05 m guarantee (`START_CUT_CLEARANCE_M`), but the baked terrain does not hold that guarantee everywhere: at four mirrored samples (t 0.3, |d| 7.5 m, e.g. (194, 305.5) m) it rises 51 mm above the outer shell, and 27 mm at (229, 256) m (t 0.45, |d| 5 m). Find why the generator lets the terrain through there, fix it, then tighten the tolerance.
- [ ] (e) Look items the developer left open: the sky is flat grey with stars rather than smoky; beyond about 40 m the sunk course reads only as a rim line; from the ground the tower ways read as floating shards; the stepped bank beside the start pipes; the groove just outside each bedded pipe rim.
