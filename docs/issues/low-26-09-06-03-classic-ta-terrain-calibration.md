# Classic ta maps: terrain sources and test calibration

Area: maps/world
Where: maps/ta_katabatic_source, classic_maps_test.cc; maps/ta_raindance_source; maps/ta_katabatic_source, KATA_height585_529.r16; classic_maps_test.cc:SpawnZonesSitBehindTheirFlag

Fix the terrain sources and base-size calibration of the ported ta maps; done when each item below is resolved.

- [ ] (a) `katabatic_ta`'s flags sit on the bowl's rim wall; the only base-like features are two hills 351 m apart, below `classic_maps_test.cc`'s 400 m floor. Either the assumed 4 m cell of `KATA_height585_529.r16` is too small (the map should be bigger) or the floor moves for this map. Developer decision.
- [ ] (b) `raindance_ta`'s heightmap is featureless rolling hills correlating at most 0.13 with raindance_t2 under every transform, so it cannot read like the original. A better source heightmap is needed.
- [ ] (c) `katabatic_ta` has a dead-flat 132.41 m plane over 7 % of the grid along the north edge (present in the `.r16`); only a crop removes it. Crop or replace the terrain there.
- [ ] (d) The test gained a 2000 mm slack constant because dangerous_crossing_t2's stands sit at the building centres; the constant is calibrated to this map, not a relation. Replace it with a real geometric relation.
