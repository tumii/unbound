# Define overcharge same-tick rule and fix visual test tautology

Area: docs
Where: overcharge state header (physics); overcharge_visual_test OverchargeColorTest.IsTheSharedShockHue

Done when the rule is documented and tested and the visual test asserts something independent.

- [ ] (a) No header says what happens when two overcharge sources land on the same tick (which duration wins, whether they stack). Define and document the rule and pin it with a test.
- [ ] (b) `overcharge_visual_test` `OverchargeColorTest.IsTheSharedShockHue` repeats the defining expression and cannot fail. Make it assert something independent.
