# Volume contact picks the layer above for a round entering a closed tunnel band

Area: physics, maps
Where: `src/unbound/physics/volume_contact.hpp` `classifyVolumeContact` (judged at the start-of-tick z)

A round entering rabbit_hole's tunnel through its closed band is classified against layer 2 at its start-of-tick z (and gets the 1.1 m slope lift), so its map contact lands off its path; the projectile path rule re-takes such contacts on the flown segment, which hides the fault for rounds only. Done when the face choice itself picks the face the segment crosses, so the path rule fires only on real outliers (check with the path-rule sweep in `physics/projectile_path_rule_test.cc`).
