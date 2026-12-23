# A rope snaps at the box it is hooked to

Area: physics
Where: `src/unbound/physics/grapple_step.cpp`, step 6 of `updateRopePivots`

A deployable is no wrap target, so the rope is cut, with the arm's cooldown, when its own box comes between owner and hook: the box falls past the owner, or the band pulls the owner past it. With a free owner 899 of 1,289 ropes on falling deployables snap (most of them at their own box) and 521 of 1,499 on resting ones.
A cure is a rope that bends round deployables: pivots would need the deployable's id and would have to move with it.
Drivers: `probes/rope-deployable-coder`.
Done when a rope bends round the box it is hooked to, as a test, or the developer accepts the snap.
