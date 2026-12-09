# Throw origin inside thrower capsule or solid

Area: physics
Where: throwOrigin; k_owner_collision_grace (physics/projectile.hpp), throwOrigin (unbound/kinematics/weapon_pose.hpp)

`throwOrigin` can place the round inside the thrower capsule; done when it clears the capsule (or grace extends).
- [ ] (b) Steep downward throw spawns the round inside the thrower and self-hits: A round thrown steeply down stays inside the thrower's capsule at the last graced tick and hits its own thrower on the first un-graced step. Affected pitches: light -89..-78 (-87..-81 in the latest measure), medium -89..-71, heavy -89..-62; worst penetration 276 / 487 / 594 mm. The invariant holds for pitch >= -60. Fix the throw origin or extend the grace until the round clears the capsule. Decided (plan-sized): the owner-collision grace lasts until the round clears the owner's capsule (sim change).
