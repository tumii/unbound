# Path rule can put the flag beyond the map-edge wall

Area: physics
Where: `src/unbound/physics/projectile.cpp` `stepProjectile`, the path-rule block after the containment backstop; `k_landing` rounds (`walled_by_edge`)

For the flag `exit_t` is never set, so the path rule's segment `S = prev_pos -> crossing_pos` is the unclamped tick end and can reach past `max_x`/`max_y`; the edge-wall clamp only touched `new_pos`. With no solid sample the flag ends past the wall for one tick (the next edge clamp snaps it back). With a solid sample past the edge and a steep-down `S`, the re-taken contact can land it there (`k_stuck`), and a resting landing round never moves again. Needs a 250 mm layer misclassification on a tick crossing the map edge, so rare. Done when the path rule applies the edge-wall cut to `S` (or re-clamps to the wall bounds) for `walled_by_edge` rounds, with a test.
