# Path rule divides by a zero-length segment

Area: physics, determinism
Where: `src/unbound/physics/projectile.cpp` `stepProjectile`, path-rule block (`path_normal = -seg / seg_len`)

With `seg_len == 0` (a gravity-free `k_free` round at rest pushed more than radius + `k_impact_off_path_mm` by a ground or ceiling clamp, with `prev_pos` solid at tolerance 0 but not at `k_ground_epsilon_mm`) the rule still fires and the solid branch divides by zero; for a bouncing kind the NaN normal becomes a NaN velocity that `toExactSpeedVec` rounds (undefined behaviour in the kernel). No production round is known to reach it. Done when the zero-length case is guarded (no re-take, or the backstop's hold) and covered by a test.
