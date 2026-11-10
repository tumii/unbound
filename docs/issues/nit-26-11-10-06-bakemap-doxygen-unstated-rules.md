# bakeMap's Doxygen leaves three rules unstated

Area: world (map compile)
Where: `src/unbound/world/map_compile_lib.hpp` (`bakeMap` Doxygen)

A tester writing `bakeMap` tests from the header alone had to learn three rules elsewhere:
- (a) layer 0 may not have hole samples, and (b) the layer count must be odd: both are known only from the bake's error messages;
- (c) where a sample sits in plan (`x = ix * cell - (w - 1) * cell / 2`, likewise y): the Normals paragraph tests plan points half a cell from a sample against footprints in world millimetres, but the position comes only from `sampleGround`'s "centred grid" wording.

Done when the `bakeMap` Doxygen states all three, so its tests can be written from the header.
