# Skeleton/solveTwoBone robustness, untested branches, nits

Area: arms/animation
Where: solveTwoBone; detail::clampedToReach; skeletonHolds (unbound/modelling/suit/suit_geometry.hpp); Bone; skeleton tests

Skeleton solver items; done when each is hardened, tested or fixed.
- [ ] (a) solveTwoBone square-root sensitivity at the inner limit: `solveTwoBone` keeps the same square-root sensitivity at the inner limit `|first - second|`; nothing clamps onto that sphere today. Treat a distance within rounding of the inner reach as folded, as a distance within `k_two_bone_full_reach_tolerance_mm` of full reach already gives the straight limb. (A magazine target beyond the left arm's reach is placed at `reach - 1.1e-13` mm and the square root of the rounding noise gave axes off by ~1e-8 against 1e-9 in `PosedSkeletonTest` on the heavy pistol reload.)
- [ ] (c) Skeleton bone adjacency and test nits: `skeletonHolds` reaches shin and foot by `thigh + 1`, `+ 2`, an adjacency the `Bone` Doxygen does not promise; two `bodyPartPosesOn` tests are tautological against `bodyPartPoses`/`posedBodyPartPoses`.
