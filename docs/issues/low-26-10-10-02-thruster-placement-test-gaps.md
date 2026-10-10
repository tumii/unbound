# Thruster stow-violation and placement-rule tests pass vacuously or cannot be written

Area: arms/animation
Where: suitThrusterStowViolations (thruster_layout_check.hpp), derivedThrusterLayout (thruster_placement.hpp), thruster_layout_check_test SuitThrusterStowViolationsTest

- [ ] (a) `suitThrusterStowViolations` is empty on every suit at every tested length, so its three tests (`IsTheDocumentedSamplingOverTheRowsStows`, `IsSortedAndDeterministic`, `ALongerFlameNeverMeetsFewerStows`) would pass against a stub returning `{}`. Done when the detection path is exercised (e.g. an overload over an injected stow list or a span of solids) by a test with a non-empty result.
- [ ] (b) `derivedThrusterLayout`'s `\pre` ("p is a row's proportions") rules out any test on a modified `BodyProportions`, so "orbs follow a body change" (monotonicity in the abdomen joint, pack rear, chest, shoulder and foot fields) is untested. Done when the `\pre` is widened to the conditions the rows static-assert (`right > 0`, `right + R <= radius`) and monotonicity tests pin the documented inputs (`abdomen_joint_up`, `backpack_rear`, not `backpack_bottom_up`).
- [ ] (c) The `forward = 0` branch of the outer foot rule (suit without a waist) is unreachable on the rows; drop it or make it observable together with (b).
