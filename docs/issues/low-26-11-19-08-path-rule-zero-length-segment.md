# Path rule zero-length guard has no test

Area: physics, determinism
Where: `src/unbound/physics/projectile.cpp` `stepProjectile`, path-rule block (zero-length `S` hold)

The path rule holds a round at its start when `S` has zero length and the start centre is inside solid with no tolerance, so `path_normal = -seg / seg_len` is never formed from a zero-length segment; the `stepProjectile` doc states it. No test reaches that branch: a round at rest pushed by a ground or ceiling clamp moves at most its radius plus `k_ground_epsilon_mm` (below the rule's `radius + k_impact_off_path_mm` trigger), and a round already outside the map rectangle (whose `S` is cut to zero at its start) found no holding contact on `flatFloor`. Done when a map state that reaches the guard is found and covered by a test, or the guard is shown unreachable and the hold replaced by an assertion of that.
