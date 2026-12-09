# Projectile table duplication, stuck rounds, crossing velocity

Area: physics
Where: CRTP projectile classes; projectile attach to deployable; projectile crossing hit

Three small projectile fixes; done when each is fixed with a test.
- [ ] (a) CRTP projectile classes duplicate the body table: The CRTP projectile classes duplicate the body table; derive from one table. Decided: each mismatch between a class constant and its `weapon::describe` row goes to the developer as its own question before the table becomes the source.
- [ ] (b) Rounds stuck on a destroyed deployable stay in the air: Rounds stuck on a deployable stay in the air when the deployable is destroyed. Detach them (let them fall) when the host is destroyed.
- [ ] (c) Crossing-hit velocity is the segment average: The hit velocity of a crossing hit is the segment average, so an early stick understates speed (direction is right). Use the velocity at the hit point.
- [ ] (d) A grapple hook held by a deployable stays in mid-air when the deployable is destroyed (src/unbound/physics/grapple_step.hpp `advanceGrappleHook`): the rope should retract or detach, which needs a deployable target kind.
