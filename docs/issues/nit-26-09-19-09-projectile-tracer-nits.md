# Projectile, tracer and rail-beam doc/test nits

Area: docs
Where: arm_c/arm_g/arm_h_railgun_* scenes, IsBeamTrailProjectileTest, reconstructor constructor; ChaingunRoundTapersToAPoint; drawTracer; addTranslucentOrientedCone; ChaingunRoundTest.MatchesChosenConstants, projectile.hpp, projectile_propertie...

Done when each item below is fixed.

- [ ] (a) Comments in scenes `arm_c/arm_g/arm_h_railgun_*` still describe the old linear fade; a beam-kind round with `despawn_requested` that exhausts `k_max_catchup_ticks` without ending is undocumented (cannot happen for the 100 ms slug); the reconstructor constructor lacks a `\brief`; `IsBeamTrailProjectileTest` lists 6 of 9 kinds (full coverage lives in `projectile_properties_test`).
- [ ] (b) `ChaingunRoundTapersToAPoint` pins the literal 0.0 (the acceptance criterion's own value); `drawTracer` lacks a `\pre`; the overload's Doxygen does not say the side normals ignore the taper.
- [ ] (c) `ChaingunRoundTest.MatchesChosenConstants` pins the literal 0.15 kg. The round's mass is stated in `projectile.hpp` and in the `projectile_properties.hpp` table, kept equal by a test (pre-existing duplication). Single-source it.
- [ ] (d) Plain `//` comment above the retention `static_assert` in `visuals.hpp`; `round_ledger_test` pins same-tick ordering by ascending id (from `std::map`, documented); mp-units types (`Vec3Point`, `TickPoint`, `MilliMeterF64`) in render headers (against GUIDELINES); the 3D tracer uses max(tapered radius, floor) instead of `projectileTrailRadiusMm` per sample; hover-mine heads are not floored.
- [ ] (e) Two rewritten `//` comments in `projectile.cpp`/`.hpp` break the comment style; `trace_b_shuriken_hit.sh:9` is over 100 columns.
