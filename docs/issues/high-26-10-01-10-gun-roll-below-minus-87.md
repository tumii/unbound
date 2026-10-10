# firingWeaponPose rolls the held gun about its barrel below -87 degrees

Area: physics
Where: src/unbound/physics/weapon_pose.hpp firingWeaponPose

Below about -87 degrees pitch, `firingWeaponPose` rolls the held gun about its barrel by up to ~90 degrees: the shot line to a 10 m target passes vertical while the aim frame does not, turning the grip away from the body. Fix in physics (a simulation change; the kernel hash is re-pinned) with a continuous roll at the pole.
