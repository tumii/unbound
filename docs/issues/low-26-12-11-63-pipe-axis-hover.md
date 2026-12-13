# A body straddling a closed pipe's axis hovers there instead of falling to the floor

Area: simulation
Where: `src/unbound/physics/collision.cpp` (`capsuleArcOverlap`, the arc-structure collision)

Found by a planner probe on `ubdev_rolling_hills`'s leaky tube (axis y 601000, z 153000, inner radius 3000 mm).

- **Symptom:** a medium whose capsule straddles the axis line of a closed arc pipe does not fall to the pipe's floor. It hovers at the axis height: each tick it sinks about 0.5 m, then is put back to the axis.
- **Expected:** it falls to the floor, where its feet rest at axis z − inner radius.
- **Repro:** `scene_replay --map ubdev_rolling_hills --spawn-xy -300000,601000,152500` with no actions for 1.5 s.
  - The trace's feet z jumps to 153000 at the second tick, then falls with vz growing to about −3000 mm/s down to about 152510, snaps back to 152979, and repeats. After 1.5 s it reads z 152859, vz −1610.
  - The same happens at x 85000 and 115000 in the open part.
  - Feet spawned at 150500 (below the axis) fall normally to 150000.
- **Reach in play:** a rider who crosses the axis at speed passes through: a recorded tube run crossed within 47 mm of it at 57 m/s with no stop. Whether a slow or standing body can get there in play is untested, hence `low`.

Done when a body spawned across the axis falls to the pipe floor and rests there.

Probably resolved, unverified: the arc solve's fallback for an axis on the pipe's axis line reported a hit against the axis point, which kept the body there. A pre-test now rejects such a capsule when it cannot reach the band (inner radius 3000 mm here), so the repro body should fall; re-run the repro and close the issue if it does. The fallback still yields that spurious hit when the capsule also reaches the shell.
