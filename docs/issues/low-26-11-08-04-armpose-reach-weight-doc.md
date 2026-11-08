# armPose's reach-weight paragraph contradicts its idle bullet and repeats flagReach

Area: animation
Where: `src/unbound/animation/arm_pose.hpp` `armPose` Doxygen, "Reach weight" paragraph; `src/unbound/animation/arm_reach.hpp` `detail::flagReach` \brief

The paragraph says that with no flag candidate the arm is "exactly `FK(k_idle)`". The idle bullet above it says the idle phase gives `I`, the tube-lift blend, which equals `FK(k_idle)` only at `L == 0`. While a tube switch lifts the arm, a test written from the paragraph expects the wrong pose. The same candidate and weight rule is also written out in full in both `armPose` and `detail::flagReach` (which also says "as documented on `armPose`"), so the two copies can drift.

Done when the paragraph says `I` for the no-candidate case and the candidate/weight rule is stated once, with the other header referring to it.
