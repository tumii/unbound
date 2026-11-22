# ta_katabatic: the ice-tunnel mouths near both bases are missing

Area: maps (classic import, TA)
Where: `maps/tools/ta_to_source.py` (`_load_bearing_rocks`, hole rule; the `hole_carve` loop in `_convert`)

TA's `SM_DS_IceTunnel_02/_04` with `SM_DS_IceTunnel_Walkway_01/_02` (tunnel z -3 to 20) open about 70 m from each flag: x -120 to -84, y -264 to -228 (flag 2) and x 248 to 284, y 438 to 468 (flag 1), manifest metres. Their `RockShard`/`WedgedIceberge` dressing is voxelized by the hole rule and fills the mouth solid, so the hole carves there are not written (Katabatic has 1 carve). No walkable tunnel floor is converted. The flag-1 side shows a doorway-sized opening at the foot of the rock, the flag-2 side is sealed, so the two bases are no longer symmetric.

Done when both mouths are either a walkable tunnel entrance or closed alike, and P-MAP-77 notes them.
