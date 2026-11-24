# Rope edge pivots ignore a box's or wedge's pitch and roll

Area: physics (grapple rope)
Where: `unbound/kinematics/rope.cpp` `localToWorld` (yaw only), used for `k_edge` pivots

`localToWorld` applies only the yaw, so on a pitched or rolled box or wedge the rope's edge pivots sit on the untilted edges, not on the drawn and collided ones. A rope wrapping a tilted structure bends at the wrong place.
Done when edge pivots use the full yaw-pitch-roll frame (`world/structure_frame.hpp`) and a test wraps a rope round a tilted box's edge.
