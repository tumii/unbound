# State human arm pose promises and re-measure rig numbers

Area: docs
Where: humanArmPoses \detail; arm_pose.hpp; posedSkeleton; humanArmPoses

Done when headers state each promise below with numbers and tests back them.

- [ ] (a) No header promises that any case steadies or that the lowered grip is within reach (criterion 8 lives only in plan and tests). Suggested sentence for `humanArmPoses`' \detail: 'For every suit, a side arm, small or medium carrier and a weapon ranked at most that class, at view pitches in [-45, +45] degrees, `rightGripPoint(B_h)` lies within `R` of the right shoulder'.
- [ ] (b) The throw-release bound in `arm_pose.hpp` rests on hand computation, not a test. Re-measure and add a test.
- [ ] (c) `posedSkeleton` promises translation and heading covariance "within floating-point rounding" without a number (tests use 1e-6 mm / 1e-9); `humanArmPoses` does not state heading covariance; the claim that only the reload blend windows carry no segment-length bound is unverified. State the tolerances.
