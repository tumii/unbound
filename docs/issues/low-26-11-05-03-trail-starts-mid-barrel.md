# A round's trail starts partway along the drawn barrel, not at its tip

Area: render, weapon geometry
Where: `src/unbound/render/renderer3d_impl.cpp` `seedTrail` (treats the round's `prev_position` at age 0 as the muzzle); the drawn gun's barrel length against the sim's muzzle point (`heldGunMuzzleAnchor`, `kinematics/weapon_pose.hpp`)

Seen in scene-viewer side shots of a still medium firing the disc launcher M at 1280x720 (medium confidence on the cause): the trail's near end begins about 60 px behind the drawn barrel tip, along the barrel. Present on a standing shooter, so it is not the moving-shooter lead. Either the drawn gun model extends beyond the sim's muzzle point, or the trail's first segments are too faint to see.

Also seen in a replay first-person POV (a followed agent, which now draws its gun as the ego does): the disc trail enters as a wide translucent band from the screen edge above or beside the gun, not from the drawn muzzle, 30 to 80 ms after the shot no round is visible above the gun (`generated/capture/follow-fp-viewmodel/after-pov1-med/frame_000005.png`, `after-pov0-med/frame_000007.png` to `frame_000009.png`; `main` draws the same band, `before-pov1-med-t/frame_000005.png`). Possibly the shooter moving after the fire; next to a drawn gun it reads as "the shot did not come from my weapon". The band's width is ISSUE 26-09-07-08 (b).

Done when a still side shot of each gun class shows the trail or round starting at the drawn barrel tip, with the cause named (model length or muzzle point).
