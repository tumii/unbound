# The flag-carry arm pose is inside the helmet looking level to up

Area: animation
Where: `src/unbound/animation/arm_rig.hpp` (`ArmKeyframe::k_flag_carry`, `armKeyframeDirections`); the "Flag reach" clause of `armPose`'s body clearance (`src/unbound/animation/arm_pose.hpp`)

The utility arm's flag-carry pose (segments 1 and 2 straight up the chest, the hand straight back) sits inside the drawn helmet when the view is level or raised: the upright upper arm is behind a head that tilts back. Measured head+jaw margin (segment radius subtracted): light -8.4 mm at pitch 0, -32.9 at +20, -61.5 at +45; medium -23.6 at +20, -55.9 at +45; the heavy stays outside (at least 65 mm). The flag reach over the head shares segments 1 and 2 with the carry, so it grazes the back of the light's and medium's helmet in the same way.

Tilting segments 1 and 2 back (or moving the root) would fix the carry and the reach together; the reach's clearance relation is stated against the carry, so it follows.

Done when `FK(k_flag_carry)` stays outside the drawn head and jaw on every suit for view pitches in [-80, +45] degrees, or the developer accepts the graze.
