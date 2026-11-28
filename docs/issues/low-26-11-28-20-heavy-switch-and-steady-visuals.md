# Heavy switch and steady: second gun in the hand, yellow grip fingers, left arm across the helmet

Area: animation
Where: `src/unbound/animation/human_arm_pose.cpp` (switch rules and the steady hold); the weapon part draw (`render/entity_effects.cpp` `addWeaponPart`) for (b)

Seen by the art critic in scene-viewer shots of the heavy (`--suit heavy --suit-model mesh --weapons sword,pistol,chaingun_s`):
- [ ] (a) During a pistol -> chaingun S switch the right hand holds the pistol while the chaingun already hangs beside it, so two weapons show in one hand for about 60 ms (orbit cameras front and back, about 40-70 ms after the switch press).
- [ ] (b) With the chaingun S settled, yellow finger-like geometry beside the chaingun on the right side points away from the gun; unclear whether it is the grip mesh or a hand colour mix-up (front camera).
- [ ] (c) In the full steady at +20 and +35 pitch the heavy's left forearm and upper arm cross directly in front of the helmet; possible arm-through-head interpenetration (front camera; a close side or top camera would settle it).
Done when each item is confirmed fixed or confirmed fine by a close shot.
