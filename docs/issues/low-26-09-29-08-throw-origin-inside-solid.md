# Throw origin inside thrower capsule or solid

Area: physics
Where: throwOrigin, stepProjectile; k_owner_collision_grace (physics/projectile.hpp), throwOrigin (unbound/kinematics/weapon_pose.hpp)

`throwOrigin` can place the round inside the thrower capsule or solid; done when it clears the capsule (or grace extends) and low-ceiling behaviour is tested.
- [ ] (a) throwOrigin may sit above the capsule top and inside solid geometry under a low ceiling: `throwOrigin` may sit up to about 190 mm above the capsule top and inside the thrower's capsule radius at steep downward aims (owner grace covers self-hits); under a low ceiling a grenade may spawn inside solid geometry; what `stepProjectile` does then is untested.
- [ ] (b) Steep downward throw spawns the round inside the thrower and self-hits: A round thrown steeply down stays inside the thrower's capsule at the last graced tick and hits its own thrower on the first un-graced step. Affected pitches: light -89..-78 (-87..-81 in the latest measure), medium -89..-71, heavy -89..-62; worst penetration 276 / 487 / 594 mm. The invariant holds for pitch >= -60. Fix the throw origin or extend the grace until the round clears the capsule.
