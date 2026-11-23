# Flag reach: steps where a sweep first touches the helmet side-on

Area: animation
Where: `src/unbound/animation/arm_reach.hpp` `detail::flagReachSweep`, `detail::flagReachChain`

The chain is continuous in the grip except where a sweep first touches the fitted helmet side-on. Measured: on the heavy at full reach, 85 and 105 mm jumps at bearings of about 5.5 and 110 degrees left of the heading at 1501 mm; on the medium at aim pitch −45, bearing 0, a steep stretch near 2559 mm (largest 1 mm step 3.39 mm against 1.73 mm per 10 mm). The arm follow's rate floor smooths it on screen; the distance-continuity test leaves the pitched stance out for this reason.

Done when a sweep slides around the contact instead of stopping on it, the chain's continuity in the grip holds without the side-on exception, and the pitched stance is back in `ArmPoseFlagContinuityTest`.
