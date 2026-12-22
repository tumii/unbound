# Ropes snap on tapered towers

Area: physics
Where: `unbound/kinematics/rope.cpp` (`frustumSide`), seen in step 3 (the owner's leg) of `updateRopePivots` in `src/unbound/physics/grapple_step.cpp`

A rope wound round a tapered frustum can take a second pivot on the same frustum and then snap, though nothing else is in its way.

- **Cause:** `frustumSide` takes one radius, the surface's at the mean height of the two rope neighbours. A contact below that height (above it on a frustum that widens upward) lies where the surface is wider, so it sits inside the solid, and the leg that starts there touches the pivot's own structure at once.
- **Size:** in a trial with 256 poses per shape, chosen to provoke it (a fixed anchor beside the tower, the owner circling it up to 1.5 turns), ropes snapped in 132 poses on `ubd_drop`'s 6000 to 5000 mm towers (21755 mm high), and in 78 and 56 on its 1700 to 1500 mm towers (8852 and 28986 mm high). On a straight cylinder none did. The shares are not a rate in play.
- **Far leg:** step 4 leaves out the last pivot's own structure when that pivot is `k_round`, so it adds no such snaps; the leg can still run through the wider part of the frustum, by up to the difference of the end radii less 15 mm (about 0.5 m on a 6000 to 5000 mm tower with both rope ends within its height).
- **Tried:** the same exclusion for the first pivot in step 3 gave 40, 0 and 0 snaps on the three shapes and no second pivots. It was not tested otherwise.

Done when a leg follows the cone itself, with a test that winds a rope round a tapered frustum and keeps one pivot without a snap. The radius at each contact alone may not be enough: a leg that runs steeply down is tangent to a cylinder and can still dig into a widening cone. `expectOneBendWithItsFarContactInTheSolid` (`grapple_step_test.cc`) asserts today's approximation and goes with the fix.
