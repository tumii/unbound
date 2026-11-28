# Side-arm hold: released hand in first person, half-released pose, heavy surface spots

Area: animation
Where: `src/unbound/animation/human_arm_pose.cpp` (`humanArmPoses` side-arm support weight), heavy suit mesh shading

- [ ] (a) When the light looks down past its support release (about -45 and below), the released left hand, open and back to the camera, fills about 150x150 px left of centre in first person at 720p, where a player aims at someone below (`generated/sv/sidearm-hold/light/pistol/first/p-60_1280x720/600.png`, `p-45`). Correct: the free hand low or out of frame.
- [ ] (b) In the eased band (support weight below 0.5) the left hand lies open across the belly, neither on the gun nor at rest: light revolver and shotgun at -45, all light side arms at +45 (`.../light/revolver/front/p-45_1280x720/600.png`, `.../light/pistol/front/p45_1280x720/600.png`); possible finger contact with the belly at +45.
- [ ] (c) Pre-existing: strong white specular patches on the heavy's chest and knees read as holes, and a black blob sits at the far heel in the side view (`.../heavy/pistol/front/p0_1920x1080/600.png`, `.../heavy/pistol/side/p0_1920x1080/600.png`).
Done when the released and eased left hand reads as a deliberate rest pose and stays out of the first-person aim area, and the heavy surface spots are gone.
