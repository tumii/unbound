# Wrist laser stays on while the speed lance is out

Area: kinematics / render-3d
Where: `unbound/kinematics/wrist_laser.hpp` (`laserShown`), `src/unbound/animation/human_arm_pose.hpp` (the lance rule overrides the laser arm, so the stud rides the left hand on the lance)

With a large-carrier gun current (heavy, mortar) the laser lights after its warm-up while the lance is held out. Its beam starts at the left hand on the lance and runs along the view, not the shaft: level in side view while the lance angles up. In first person a second bright line runs from the bottom edge to the crosshair beside the lance tip, clutter at the one spot the player aims.

- [ ] Decide: is the laser off while the lance is out (`laserShown` false while `speedLanceOut`, sim-side since the laser ray is sim state), or does the beam keep its own source and lose the line to the crosshair?

Done when no beam starts on the lance hand and first person shows no second line to the crosshair while the lance is out.
