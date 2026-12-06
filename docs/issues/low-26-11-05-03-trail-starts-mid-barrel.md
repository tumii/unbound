# A round's trail starts partway along the drawn barrel, not at its tip

Area: render, weapon geometry
Where: `src/unbound/render/renderer3d_impl.cpp` `seedTrail` (treats the round's `prev_position` at age 0 as the muzzle); the drawn gun's barrel length against the sim's muzzle point (`heldGunMuzzleAnchor`, `kinematics/weapon_pose.hpp`)

Seen in scene-viewer side shots of a still medium firing the disc launcher M at 1280x720 (medium confidence on the cause): the trail's near end begins about 60 px behind the drawn barrel tip, along the barrel. Present on a standing shooter, so it is not the moving-shooter lead. Either the drawn gun model extends beyond the sim's muzzle point, or the trail's first segments are too faint to see.

Done when a still side shot of each gun class shows the trail or round starting at the drawn barrel tip, with the cause named (model length or muzzle point).
