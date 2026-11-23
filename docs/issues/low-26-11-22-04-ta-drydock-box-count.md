# ta_drydock carries 24,310 solids, mostly voxelized rocks

Area: maps (classic import, TA), render cost
Where: `maps/tools/ta_to_source.py` (`_load_bearing_rocks`, hole rule (b))

Load-bearing rocks are voxelized whole. Cell contact for "rests on" removed only 24 rock instances; most rock boxes come from the hole rule, which is still decided by bounding boxes: any rock whose x/y box covers a hole square and whose bottom lies under the ground qualifies (Drydock has 765 hole vertices, 158 carves). The plan estimated about 6600 boxes. The CPU bench shows no cost (sim mean 0.007 ms with one agent); GPU frame time is unmeasured (P-MAP-78).

Done when P-MAP-78 passes, or the hole rule requires rock surface cells inside the hole square's columns within 1 to 2 m of the terrain there (count boxes per rule first), or only the supporting part of a rock is voxelized, with floaters still at 0.
