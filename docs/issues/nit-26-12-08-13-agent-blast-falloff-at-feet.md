# Agent blast falloff is measured at the feet

Severity: nit. Area: combat.

`applyExplosionForce` (`src/unbound/physics/explosion.hpp`) takes an agent's falloff at its feet point, not at the nearest point of its capsule, so a burst at head height reads as farther than it is and its push at the feet points down.

Decided: the Tribes 2 rule becomes the only agent rule (planned as its own change).
