# The flag reach keeps the claw out of the first-person view

Area: animation, capture
Where: `src/unbound/animation/arm_reach.hpp` (flag reach chain)

In video 08's `c2a_pov` (scene `s2a`, a medium walking in looking 30 degrees down at the flag on the slope) no frame from raw 900 to 2333 shows the utility arm or its claw, with either look (`look:9.74,-30@4000` or `look:12.74,-30@4000`). The third-person `c2a_tp` at raw 1407, when "picked up" is already in the kill feed, shows the arm raised above and in front of the helmet, claw at head height; it never reaches down toward the flag below the eye, so no first-person pitch catches it (art critic). The developer's review asked for the arm to be seen grabbing in first-person slow motion. The arm and claw are drawn in first person elsewhere (`c1d_pov` at about raw 900, the throw).
Done when a first-person grab of a flag on the ground below the eye shows the claw reaching toward the flag for at least 100 ms before the grab, judged on `s2a`'s `c2a_pov`.
