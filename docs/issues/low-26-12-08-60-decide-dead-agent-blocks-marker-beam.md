# Decide: should a dead or spawn-held agent block the marker's beam

Area: physics
Where: `src/unbound/physics/deployable_step.hpp` `stepMarker`; `src/unbound/physics/laser_ray.hpp` `castLaserRay`

`stepMarker` casts every ray against the capsule of every agent in the list it gets, so a dead (`armor <= 0`, not yet pruned) or spawn-held agent first on the ray blocks it: a live enemy behind it is neither tracked nor marked (pinned by `StepMarkerTest.ADeadAgentBetweenTheBeamAndTheEnemyBlocksIt` and `ASpawnHeldAgentBetweenTheBeamAndTheEnemyBlocksIt`). In `stepWorld` a dead agent exists only within its death tick, but a spawn-held agent stands there for the whole hold. The wrist laser (`laserRayAgent`) and the ballistic mark use the same cast.
Options: (1) keep it: every capsule is solid to a laser (recommended: one rule for every laser, and a spawn-held body is visibly there); (2) make the marker's rays pass through dead and spawn-held agents (a filter on the agents `stepMarker` hands to `castLaserRay`); (3) the same for every laser cast.
