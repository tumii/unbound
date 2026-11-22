# Flag headroom: the frustum disc rule is missing from the public docstring

Area: maps (classic import)
Where: `maps/tools/classic_placement.py` (`clear_flag_headroom`, `_disc_hits`); `maps/tools/classic_interior_maps_test.py` (`test_nothing_in_a_flag_column_touches_its_stand_disc`)

`clear_flag_headroom` documents the disc test as stand-disc samples plus the footprint centre, but `_disc_hits` also counts a frustum whose circle comes within the stand radius; only the README and the private docstring state it, so the test for it is pinned from outside the header. The map-level disc test builds a tilted structure's footprint from its yaw only and ignores pitch and roll (no tilted piece is near a flag today).

Done when the public docstring states the frustum rule and the map test takes a tilted footprint from its world corners.
