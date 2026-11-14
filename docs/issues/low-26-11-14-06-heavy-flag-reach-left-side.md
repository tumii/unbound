# Heavy's flag reach on its left: no lean, claw on the large arm's load

Area: arms/animation
Where: `src/unbound/animation/arm_reach.hpp` (`flagReachJoints`, `flagLean`), heavy suit geometry

With the flag on the heavy's left (the large arm's side), the utility arm does not lean across the head by design; it swings slightly forward and its hand bends over the helmet, and the claw ends on the edge of the large arm's green load, so from behind it reads as gripping the other arm rather than reaching for the flag (`generated/sv/arm-lean/heavy_r60_close/50.png`, `heavy_r60_back`). The forward swing alone gains 261 mm at 15 degrees left, 72 mm at 60 and 2 mm at 90. A lean across the head needs the large arm as an obstacle.
Done when the heavy's hand stays clear of the large arm's load for a flag on its left and points toward the flag, or the developer accepts the current pose (P-ARM-51).
