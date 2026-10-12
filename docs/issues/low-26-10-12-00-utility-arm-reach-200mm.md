# Utility arm at 200/200/400 mm leaves the arm gun unreached at most aims

Area: arms/animation
Where: suit_geometry.hpp (`firing[k_right_shoulder]`, `ArmHang`, rows), arm_layout.hpp (continuity paragraph of `armFiringViolations`), arm_rig.hpp (`k_hold_in_view`), arm_layout_test.cc (`UnreachedAimsAreLogged`), arm_layout_smoke_test.cc

The arm segments are 200/200/400 mm on every suit, but `firing[k_right_shoulder]` and the other hand-set arm row values were placed for 310-450 mm arms.
- [ ] (a) The railgun is `k_unreached` at 35 of 37 pitches on the medium (level included), 33 on the heavy, 23 on the light; `ArmLayoutSmokeTest` logs "no settled frame reached" for the medium and heavy arm slot. The arm firing, ready and hang promises on the shipped rows are logged as `[measured]` (1274 firing, 1516 ready, 145 hang lines), not asserted; `arm-base-arm-near` logs the drawn arm 48-51 mm inside its segment radius on parts 2 and 3.
- [ ] (b) `arm_layout.hpp`'s continuity paragraph still quotes the 310-450 mm out-of-band turns (7.73/4.21, 10.76/2.40, 15.30/4.73 deg); `ArmLayoutContinuityTest` now logs 3.20/4.97, 1.78/4.13, 4.36/4.83.
- [ ] (c) `k_hold_in_view`'s source note says it was derived for 310 and 450 mm segments and quotes first-person frame shares measured on them.
Done when the arm reaches its gun across the fire band on every suit and the arm promises are asserted again on the shipped rows (needs a plan: re-place `firing[k_right_shoulder]` and the hand-set arm rows for 200/200/400), and (b), (c) state today's values.
