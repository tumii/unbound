# Overcharge throw refund leftovers

Area: physics
Where: `src/unbound/physics/arm_step.cpp` (`takeArm`, the arm block and the `takeLate(ActionKind::k_arm_throw)` loop); `src/unbound/physics/physics_world_test.cc`

From review of the overcharge refund. Done when each item is fixed or accepted.

- [ ] (a) When the refund brings the pouch back to capacity, `arm.refill_remaining_ns` keeps the commit's countdown for one tick (full pouch, non-zero timer, against `AgentArm`'s "0 = not currently refilling"); the next tick resets it. A HUD reading the timer could show refill progress on a full pouch for one tick.
- [ ] (b) Latent: a late `k_arm_throw` is admitted with only "not grapple, not overcharged" and does not check that a release is pending, nor that the body is held (a held body admits it too). A throw refunded at tick T plus a late client throw for T applied after the overcharge ends would both spawn and refund the item. Unreachable while every overcharge (shortest 1 s) outlasts `k_action_late_window_ticks` (20 ticks); becomes reachable if overcharge gets shorter.
- [ ] (c) Tests: `StepArmOverchargeGateTest...ThePouchIsRefundedTheCooldownCleared` asserts `items_ready > ready_after_commit` where the contract gives exactly `min(+1, capacity)` (pinned elsewhere); the refund smoke's last assertion would also pass without the cooldown clear (1 s overcharge against a 300 ms grenade cooldown); `projectile_test.cc`'s `AllegianceHit` wraps a single int.
