# Belt-height mains push the medium's small stow into the upper main and the carrier rest boxes

Area: arms/animation
Where: derivedStowFloor, stowFitDeferred, suitThrusterStowViolations; thruster_orbs_step_world_test (ball vs stow), carrier_arm_pose_test OnEveryDefaultLoadoutNoPairEntersTheOtherPairsRestBox

The bottom-row mains sit at belt height, so `derivedStowFloor` (top of the highest main) seats the small stow on the medium's `k_main_upper` ball: stow 11 solid 0 enters that ball by 6 mm, and the medium's carrier 3 enters slot 3's rest box by 6 mm.
Moving the orb does not help (lower breaks the outermost main's straight-out jet, higher adds stow-field hits); the stows must be re-laid.
Both checks are logged `[measured]` on the medium (ball vs stow also on the heavy, which today has none) and asserted on the light; the medium and heavy stow fit is deferred (`stowFitDeferred`).
Done when the stow re-lay puts every orb ball clear of every stow and no carrier pair enters another pair's rest box on any suit, and both checks are asserted on every suit again.
