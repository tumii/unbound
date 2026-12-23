# Capsule and projectile map-collision ordering

Area: physics
Where: physics/body_contacts.cpp:resolveBodyContacts; physics/projectile.cpp:stepProjectile

Make the capsule and projectile map-collision paths agree; done when both build the region cylinder the same way.
- [ ] (b) `stepProjectile` builds its region cylinder inline (`stopAtRegions`) rather than through `bodyCylinder`, so a round is not inset by the grounded tolerance (a round resting exactly on a region's top can read as inside it). No observed defect.
