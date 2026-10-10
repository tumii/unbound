# Check the 60 degree walk-support boundary on ramps and spheres

Area: movement
Where: `skiOmnidirectionalAccel` in src/unbound/physics/movement.cpp; drop map spheres; `k_walk_support_cos`

Both items concern `k_walk_support_cos` (60 degrees, normal.z = 0.5) deciding walk versus ski/slide; done when a ramp descent gains speed in a test (or the cause is documented) and the sphere flank rest behaviour and its acceptance statement agree.
- [ ] (a) Skiing down ramps feels slow: Sliding down ramps (e.g. the large NW rolling-hills ramp) shows almost no speed uptake. Investigate whether terrain skiing bleeds tangential speed compared with the attached-ride path, and whether the 60 degree `k_walk_support_cos` boundary (normal.z = 0.5, `>=` walkable) puts the big ramps on the walking path instead of the ski path. Re-check under the current ski model; done when a ramp descent gains speed in a test or the cause is documented.
- [ ] (b) Suit rests on a sphere flank up to the 60 degree walk limit: A suit rests on a sphere flank up to the 60 degree walk limit, so the acceptance statement "slides off" holds only for steeper flanks. Done when either the sphere profile or the criterion is changed so they agree (decision with the developer if the geometry is kept).
