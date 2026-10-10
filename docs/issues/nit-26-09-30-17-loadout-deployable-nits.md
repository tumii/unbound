# Loadout screen and deployable-choice cleanup

Area: docs
Where: `drawLoadoutScreen`, `applyUtilityChassis`, `setArmItem`, `isDeployableArmItem`, `deployableArmItems()`, loadout_screen.cpp; unbound/game:deployable_choice_test; app:loadout_screen_test; deployable_label

Done when each item below is fixed.

- [ ] (a) `drawLoadoutScreen`'s Doxygen still mentions an "arm-item combo". `applyUtilityChassis` repeats `setArmItem`'s k_bouncy/k_explosive fallback. `isDeployableArmItem` and `deployableArmItems()` spell the list twice (pinned together by a test). An inline comment in `loadout_screen.cpp` and two in the test violate the guidelines. `ArmCategoryLabelTest` asserts label strings that should not be tested. Done when each is removed or deduplicated.
- [ ] (b) Tests for the deployable rules exist twice (`unbound/game:deployable_choice_test` and `app:loadout_screen_test`); `IsUsableInConstantExpressions` is a compile-time check dressed as a runtime test; the `deployable_label` values are not stated to be strings in the endpoint comment.
