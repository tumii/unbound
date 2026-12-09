# Carve key: a wedge carves its bottom rectangle and stands in a moat

Area: maps
Where: `src/unbound/world/map_compile_lib.cpp` `appendCarveRegions` (the `k_box`/`k_wedge` case)

A frustum, a tapered box and a sphere carve their narrowest cross-section over the terrain heights under them, but a wedge, whose top slopes from -half_z at local -x to +half_z at local +x, still carves its bottom rectangle. On `carve_slope` the ramp (wedge at (20 m, 0), yaw 30°, ground_relative) therefore sits in a pit up to about 0.6 m deep at its low end, with a dirt wall standing above its long side (`generated/sv/void-span/ramp_west`, `r2/ramp_trench_eye`); for a skiing game a ramp you drop into is a trap. Decide: apply the tapered-box rule to the wedge (only its -x side moves in), or accept moats and say so in the bake's Doxygen and the map README. Done when the wedge rule is decided and implemented.

Decided: apply the tapered-box rule to the wedge: only its -x side moves in, at the sampled terrain heights, so no moat.
