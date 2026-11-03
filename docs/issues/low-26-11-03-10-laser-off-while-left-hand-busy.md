# The wrist laser stays on while the left hand is busy

Area: kinematics / animation
Where: `unbound/kinematics/wrist_laser.hpp` (`laserWanted`, `laserShown`: sim state, read by `physics/world_step.cpp` for the laser ray), `src/unbound/animation/human_arm_pose.hpp` (the left arm's laser rule, overridden by the lance rule, so the stud rides the left hand on the lance)

Decided by the developer: the laser is off whenever the left hand cannot point because it is busy: while the speed lance is out, during a reload whose animation uses the left hand, and during weapon switch animations. It comes back on its own once the hand is free again.

Seen today: with a large-carrier gun current (heavy, mortar) the laser lights after its warm-up while the lance is out. Its beam starts at the left hand on the lance and runs along the view, and in first person a second bright line runs from the bottom edge to the crosshair beside the lance tip.

- [ ] Off while `speedLanceOut`.
- [ ] Off while a reload animation holds the left hand (`reloadMotion` engaged).
- [ ] Off while a slot switch (hand-held, tube or large-arm path) is in progress; the large carrier already waits for its switch in `laserWanted`.
- [ ] Open for the planner: whether the warm-up restarts when the hand frees, and whether the rule lives in the sim (`laserWanted`, so the ray and its hit stop too) or only in the drawn beam. The laser ray is sim state, so the sim is the natural place.

Done when no beam is drawn and no laser ray is cast in any of the three busy states, and the laser returns once the hand is free.
