# Decide: should bouncing and unarmed rounds take big chunks off deployables?
Area: weapons, deployables
Where: `unbound/game/direct_hit.hpp` `directImpactHitpoints`; `src/unbound/physics/world_state.hpp` ("Rounds on deployables"); `src/unbound/physics/projectile.hpp`

A player shoots a mine, a marker turret or a protector with a ball, an unarmed mortar shell or a boom blaster part: each takes a visible chunk of the deployable's health, although none of them explodes on it.
A round that touches a deployable deals its direct-hit demand, `directImpactHitpoints` at its speed against an immovable target, whether it bounces on, stops or is unarmed; an exploding round adds its blast on top (`RoundOnDeployableTest`).
Options: (1) keep (any heavy round hurts a deployable); (2) scale direct hits on deployables down for bouncing and unarmed rounds; (3) only exploding rounds and bullets damage deployables. Judged at P-WPN-45.
