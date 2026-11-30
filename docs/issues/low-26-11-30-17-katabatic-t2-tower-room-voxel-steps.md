# katabatic_t2: the side tower's kept room still shows voxel stair-steps at its wall feet

Severity: low. Area: maps.

On `katabatic_t2` the side tower (`stowr6`) keeps the classic room above the new top deck; its walls are clipped to the deck, but the classic voxel shell still shows stepped blocks at the wall feet and round the openings onto the two balconies (scene viewer, world frame, `--camera-at -255000,-285000,160000 --look-at -274011,-296976,153000`, and team 2 at `600000,370000,168000` toward `581022,354498,161000`). It reads as leftover voxelisation next to the clean authored deck and balconies.

Fix: in `maps/katabatic_t2_source/gen_katabatic_t2.py`, replace the kept room's wall boxes by authored walls (a few boxes or a frustum with door cuts) the way the base buildings are built; judge by the same shots showing plain walls.
