# Decide and verify classic map terrain orientation

Area: maps/world
Where: maps/t1_raindance_source, maps/t1_dangerous_crossing_source; dangerous_crossing_t2, classic importer

Settle the orientation of ported classic maps; done when each orientation is confirmed (or corrected) and recorded.

- [ ] (a) Their orientation is unconfirmed and their heightmaps are not the T2 terrain (raindance correlation 0.015, dangerous_crossing 0.297), so T1 got the T2 bases but no bridges. The developer must decide the orientation and whether T1 needs its own source terrain.
- [ ] (b) A dihedral correlation puts the drawn dangerous_crossing_t2 terrain at rot90 to its source PNG (0.79 vs 0.42) while the hand-authored tutorial matches identity. Either the classic importer rotates on purpose or a ported map is 90 degrees off. Check against `raindance_t1`/`dangerous_crossing_t1` orientation notes.
