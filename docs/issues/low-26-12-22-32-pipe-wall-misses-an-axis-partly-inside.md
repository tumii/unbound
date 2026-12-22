# A pipe's wall misses an axis that lies partly inside it

Area: physics
Where: `src/unbound/physics/collision.cpp` (`capsuleArcOverlap`, `capsuleBendOverlap`, both through `arcSectionNearest`)

An upright body whose axis is partly, even mostly, inside a pipe's wall can be reported clear.

- **Cause:** inside is judged at one point of the axis only, the one of the nearest pair between the axis and the section's boundary. In the section's plane an axis that crosses a sweep end's cut has no candidate at the crossing, so the kept pair can lie at a point outside, at a distance above the body's radius.
- **Size:** fuzzed agent bodies were missed with 96 %, 97 % and 71 % of the axis in the wall, at reported distances of 796, 523 and 551 mm. About 0.4 % of synthetic poses that cross a wall are missed, nearly all with a zero-radius axis.
- **Example:** `ubd_cave`, structure 24 (ride radius 23900, thickness 10000, straight cut at 135 degrees), light suit (radius 300, axis 1200): the axis crosses the cut 928 mm inward of its middle with its bottom 493 mm below the crossing. 42 % of the axis is in the wall, the reported distance is 328 mm, so there is no overlap.
- **Reach:** `queryStructureContacts` has it too, so the clearance check `capsuleClearOf` (`step_up.cpp`) can accept such a pose, and the start-touch query in `body_contacts.cpp` gets no contact. `firstHit` does not report such a start pose at t = 0. It is never a first contact: a body that comes from outside is found when it touches. Points and spheres are not affected.

Done when the depth inside a pipe is taken over the whole axis, so that every axis with a point in the wall overlaps, tested with an axis crossing a cut and a rounded lip.
