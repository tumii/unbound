# A rope over a tower's rim or a capsule's cap still bends at points

Area: physics
Where: `src/unbound/physics/grapple_step.cpp` `classifyContact`; `unbound/kinematics/rope.cpp` `ropePivotAxis`

A frustum's rim and a capsule's cap have no axis for a rope, so each touch becomes a fixed point and the third touch snaps the rope. At 2 m/s across the rim 383 of 400 ropes snap on a tower and 342 of 400 on a capsule.
A frustum's rim could be an edge like a pipe's open end, a cap a sphere.
Driver: `probes/rope-pivots-1` (`rim.cc`).
Done when a rope pulled slowly across a tower's rim or a capsule's cap slides over it, as a test.
