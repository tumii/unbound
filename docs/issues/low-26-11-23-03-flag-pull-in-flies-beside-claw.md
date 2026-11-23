# Flag pull-in: the flag flies beside the claw, not in it

Area: animation
Where: `src/unbound/animation/arm_reach.hpp` `flagPullInGrip`

During the 300 ms pull-in the pole and its grip stay about 100 px from the claw (scene viewer `rig_f_flag_reach.sh` `grab/100`, back camera at 1400 mm, top camera at 150 and 180 ms), so it reads as the flag sliding toward the arm rather than the claw taking it. In first person on the light the pole passes a hand's width in front of the eye at 50 ms. Seen by the art critic; the pole passes beside the suit, not through it.

Done when the grip stays in the claw throughout the pull-in and no part of the pole crosses the first-person view closer than the helmet.
