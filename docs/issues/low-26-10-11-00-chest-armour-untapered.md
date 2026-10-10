# Chest armour rings keep the untapered chest depth

Area: render-3d
Where: suit_mesh.hpp (envelope clause, `k_chest`), chest armour rings, abdomen armour

The chest thins toward its bottom face, but its armour rings keep the untapered depth. On the mannequin core layer the chest envelope is therefore measured, not promised: it overshoots `armorReach` by 5.9 mm on the medium and 9.8 mm on the heavy (`suit_mesh_test`, `suit_mesh_step_world_test` log it as `[measured]`).
Seen in pictures: in armour mode the chest's lower edge stands as a shelf over the tapered abdomen. Looking fully up (+89), the heavy's abdomen reads as two or three stepped bands, like a belt; on the untapered body this was one ledge (scene viewer `--suit heavy --suit-model mesh --camera front --weapons melee,none,none,none,none,none --do 0:look:0,89@0 --at 600`, arena). White speckle dots on the abdomen armour are to be checked against panel-line stipple.
Done when the chest rings follow the chest's forward taper and `k_chest` is asserted again, and the +89 front shows no stepped band.
