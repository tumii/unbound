# Decide: should a mortar shell that bounces back onto its shooter deal direct-hit damage?
Area: weapons
Where: `src/unbound/physics/projectile.hpp` (`k_owner_collision_grace`, direct hits by contact); `unbound/game/direct_hit.hpp` `directImpactHitpoints`; the mortar row in `unbound/common/weapon/`

A heavy fires the mortar at its own feet or at a wall 3 m away. The shell bounces back and, 0.1 to 0.5 s after the shot, hits the heavy itself, dealing a direct hit's damage before it explodes.
A round passes its owner only while its age is below `k_owner_collision_grace`; after that the owner is an ordinary target, and a contact deals `directImpactHitpoints` like any direct hit.
Options: (1) keep it (a close mortar shot is a risk the shooter takes); (2) the mortar shell never deals direct-hit damage to its own shooter, only its blast; (3) extend the owner grace for bouncing rounds until their first bounce.
