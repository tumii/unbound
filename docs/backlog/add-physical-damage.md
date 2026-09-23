* add physical damage
  * suits shall be damaged (hitpoints, not shield) if large impulses hit them
  * this aims at players hitting walls at high speed, falling down from up high or two players crashing into each other mid air
  * when hitting the ground/a structure, the non-converted part of the movement energy (we have bounce and reorientation, but some percent are lost (armor specific))
  * when hitting another player, a physically correct collision (elastischer stoss ohne drall) shall happen, damaging both parties dependent on their mass and velocity (and their elastics constants, dissipation)
  * before implementing, during planning even, run some numbers and confirm with the developer. Cases are falling from small distance (<20m) to flat straight/angled at ground/at a slope, falling from up high (>100m) straight/angled to flat ground/at slope. Armors of different weight bumping into each other at "casual" speeds (<20m/s) and a light crashing with high speed (100m/s) into a standing heavy, a heavy that moves to intercept at 20m/s.
