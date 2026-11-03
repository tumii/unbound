# Side-arm shots fly a fixed angle left of the crosshair

Area: weapons, render
Where: `unbound/kinematics/weapon_pose.hpp` (`WeaponAim`, muzzle anchor), `src/unbound/physics/weapon_pose_test.cc`

In first person at 1280x720 on a stationary medium suit, pistol and wrist crossbow rounds sit about 9 px left of centre 500 ms and 1 s after the shot. The offset does not grow between those two samples, and only those two guns were looked at. Whether it is parallax of a muzzle right of the eye that is meant to converge, or a real miss at range, is unknown.

A heavy's shotgun, first person, flat map: the pellet ring centres about 8 px left and 9 px up of the frame centre 100 ms after the shot, and hardly moves by then; no shot drew the crosshair, so frame-centre aim is assumed. Step P-WPN-47 judges it.

Done when a shot at a wall 50 m away lands on the crosshair for every right-hand gun, or the offset is recorded as intended.
