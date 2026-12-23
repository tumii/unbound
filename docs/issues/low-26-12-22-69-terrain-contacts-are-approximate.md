# Contacts with terrain and region edges are approximate

Area: physics
Where: `src/unbound/physics/volume_contact.cpp`, `src/unbound/physics/body_contacts.cpp`, `src/unbound/world/volume_sample.cpp` (`sweepBoundaries`)

What bodies and rounds hit on structures is exact; on terrain it is not (`docs/reports/2026-12-22-physics-review.md`, X4):
- terrain contact is vertical: a 500 mm sphere sits about 146 mm into a 45 degree slope;
- an agent has no swept terrain test, so a fast body can cross a thin ridge;
- a region boundary is sampled at three points of the path, so a crossing between them is missed (see also 26-12-22-38);
- the rest of the tick is dropped after a terrain contact, and contacts are taken in index order;
- lasers, melee and jets march terrain in fixed steps (`clearanceAlong`); that march is 76 % of the laser scenario's step, about 0.1 ms.
Done when a plan makes them exact, or the developer accepts them.
