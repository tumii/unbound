# Decide: should a mine's blast hurt its placer's teammates when friendly fire is off?
Area: weapons, deployables, rules
Where: `src/unbound/physics/deployable_step.hpp` (mines stamped `team_id = 0`); `src/unbound/physics/explosion.hpp` (`damageLands(source_team, target team, friendly_fire)`); `unbound/game/deployable.hpp`

In a match with `friendly_fire` off, a player's own mine still hurts and launches the placer's teammates who stand near it when it goes off; a teammate who trips it is hurt by it too.
Every mine is team-less: `placedDeployable` and `mineFromProjectile` stamp `team_id = 0`, so any agent's damage lands on it and its blast lands on everyone, whatever `friendly_fire` says (`deployable_step.hpp`, by design).
Options: (1) keep mines team-less (a mine is a hazard for all); (2) give a mine its placer's team, so with `friendly_fire` off it spares teammates and they cannot trip it; (3) team-less for tripping, but the blast follows `friendly_fire` for the placer's team.
