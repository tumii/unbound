# Loadout screen and deployable-choice cleanup

Area: docs
Where: `applyUtilityChassis`, `setArmItem`

Done when each item below is fixed.

- [ ] (a) `applyUtilityChassis` repeats `setArmItem`'s k_bouncy/k_explosive fallback, but not exactly: `setArmItem` keeps a current throwable's behaviour and payload while `applyUtilityChassis` forces bouncy and explosive. Decide which is meant, then share one helper. Decided: both keep the current throwable's behaviour and payload, through one shared helper.
