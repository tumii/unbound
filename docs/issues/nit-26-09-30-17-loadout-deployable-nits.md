# Loadout screen and deployable-choice cleanup

Area: docs
Where: `applyUtilityChassis`, `setArmItem`, `k_deployable_arm_items`; unbound/game:deployable_choice_test; app:loadout_screen_test; deployable_label

Done when each item below is fixed.

- [ ] (a) `applyUtilityChassis` repeats `setArmItem`'s k_bouncy/k_explosive fallback, but not exactly: `setArmItem` keeps a current throwable's behaviour and payload while `applyUtilityChassis` forces bouncy and explosive. Decide which is meant, then share one helper. `k_deployable_arm_items` has no Doxygen of its own.
- [ ] (b) Tests for the deployable rules exist twice (`unbound/game:deployable_choice_test` and `app:loadout_screen_test`); `IsUsableInConstantExpressions` is a compile-time check dressed as a runtime test; the `deployable_label` values are not stated to be strings in the endpoint comment.
