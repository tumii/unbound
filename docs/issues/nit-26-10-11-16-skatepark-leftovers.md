# Skatepark generator and test leftovers

Area: maps, world
Where: maps/skatepark_source/gen_skatepark.py, src/unbound/world/skatepark_map_test.cc

- [ ] (a) Region cost per column: each stadium C polygon has about 860 vertices, and its bounding box covers half the map, so `solidIntervals` and `nearestBoundaries` test about 860 vertices (plus the 414-vertex trench near y = 0) for every column. The map-edge sides are also densified every 4 m, which only the cave sides need. Unmeasured; a watch item.
- [ ] (b) Tests: the comment "The four floor dips (layer 0)" is stale (they are on layer 2). No test pins the wall-run wall size (20 m x 8 m) or the 2 m step toward the centre. The 0.25 m shell-clearance tolerance is looser than the generator's 0.05 m guarantee.
- [ ] (c) `skatepark_sky.png` sits beside the JSON instead of under `skatepark_source/skybox/` like other maps' skies, and `write_sky` repeats `write_png16`'s `chunk()` helper.
- [ ] (d) The canyon region is built without `region_polygon`, so it skips `sharpen_corners`. Harmless today: it has no corner sharper than 15°.
- [ ] (e) Look items the developer left open: the sky is flat grey with stars rather than smoky; beyond about 40 m the sunk course reads only as a rim line; from the ground the tower ways read as floating shards; the stepped bank beside the start pipes; the groove just outside each bedded pipe rim.
