# A late arm commit is gated on this tick's refilled pouch, an in-time commit on the previous count

Area: physics
Where: `src/unbound/physics/arm_step.cpp` (`takeArm`: the `pouch_ready` gate of the late `k_arm_commit` loop versus the `arm_items_input` passed to `stepArm`)

A late `k_arm_commit` is admitted when the running pouch count (after this tick's refill and railgun spend) has an item; an in-time commit goes through `stepArm`, which gates on `prev.live.arm.items_ready` less this tick's late releases. On the tick a refill lands on an empty pouch, a late commit is admitted and an in-time one is refused; when a railgun round spends the last item, the reverse can happen. Deciding and applied steps agree, so nothing desyncs, but the two authored paths judge the same action against different counts. The behaviour predates the move into `arm_step`; the kernel identity hash pins it.

Done when both paths read one count (kernel hash re-pinned on purpose), or the split is confirmed as intended and documented on `takeArm`.
