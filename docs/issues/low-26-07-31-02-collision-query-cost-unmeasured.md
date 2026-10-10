# Measure and bound collision and volume-query cost

Area: physics
Where: queryStructureContacts, classifyStructureSupport, nearestStructureSurface; render3d/camera_arm.cpp, solidIntervals, classifyVolumeContact; debris collision per step

Profile the per-tick and per-frame collision cost below and add the cheap fix (grid, cache, cap) only where the measurement justifies it; done when each item is measured and either fixed or recorded as acceptable.
- [ ] (a) Structure queries loop over every structure (no broad phase): These three loop over every structure with only a bounding-sphere reject: O(bodies x structures) per tick. Fine for a room or building; an interior complex of hundreds of primitives would dominate tick cost. Structures are static map data, so a uniform grid or AABB tree built once at load would suffice. Measure before building it.
- [ ] (b) Volume-query and camera-arm cost unmeasured: The third-person camera arm marches pivot to camera at `k_camera_arm_step_mm` (250 mm) then bisects `k_camera_arm_refine_iterations` (20) times, calling `solidIntervals` at every sample (tens of allocating calls per camera per frame on the render thread). On maps with layers/regions every agent pays two `classifyVolumeContact` calls, two `nearestBoundaries` probes and one boundary sweep per tick, all allocating; projectiles pay a lighter version. Never profiled. Measure; cheap answers: a coarser arm step, a cached last-hit interval, a non-allocating interval query.
- [ ] (c) Death-debris collision cost unmeasured: Collision cost per step grows as 1/contact radius for small pieces (palm ~17 casts per step at 12 m/s), up to 448 pieces on the render thread; unmeasured. Measure frame cost and cap if needed.
