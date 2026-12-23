# A rope over a tower's rim or a capsule's cap still bends at points

Area: physics
Where: `src/unbound/physics/grapple_step.cpp` `classifyContact`; `unbound/kinematics/rope.cpp` `ropePivotAxis`

A frustum's rim and a capsule's cap have no axis for a rope, so each touch becomes a fixed point and the third touch snaps the rope. At 2 m/s across the rim 383 of 400 ropes snap on a tower and 342 of 400 on a capsule.
A frustum's rim could be an edge like a pipe's open end, a cap a sphere.
Two cases of a rope hooked on a tower's flat end leave it inside the tower:
- it also bends at another solid standing in or on the tower, such as a roof slab flush with its top: 48 of 3,868 hooks on the towers of all maps, over up to 13 m; in the one looked at (`raindance_t1`) about 40 mm deep;
- the owner is inside the extended cone of a low, strongly flared tower (`ta_arx_novena`): 0.6 m of rope.
Drivers: `probes/rope-pivots-1` (`rim.cc`), `probes/rope-pivots-coder` (`tops.cc`).
Done when a rope pulled slowly across a tower's rim or a capsule's cap slides over it, as a test.
