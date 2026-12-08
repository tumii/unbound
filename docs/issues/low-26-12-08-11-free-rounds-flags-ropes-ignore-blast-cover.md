# Free rounds, flags and ropes ignore blast cover

Severity: low. Area: combat.

`applyExplosionForce` (`src/unbound/physics/explosion.hpp`) reduces agent and deployable splash by map cover, but free projectiles (flying flags included), planted flags (`plantedFlagBlastVelocityDelta`) and rope cuts (`cutRopesByDamage`) still take a blast through walls.
Decide whether each should use `blastCoverage`.
