# Capsule and projectile map-collision backstop and ordering

Area: physics
Where: physics/body_contacts.cpp:resolveBodyContacts; physics/projectile.cpp:stepProjectile

Make the capsule and projectile map-collision paths agree; done when the resolution order is shared (both paths have their insideSolid backstop).
- [ ] (b) Ego and projectile map-collision paths differ in order: Both paths run the same edge walls, region sweep and push-outs, pinch clip and interval clamps through shared helpers, but `stepProjectile` resolves structures after the pinch and vertical clamps while `step()` resolves them before, and builds its region cylinder inline rather than through `bodyCylinder`, so a round is not inset by the grounded tolerance (a round resting exactly on a region's top can read as inside it). No observed defect; unify when the projectile path next changes.
