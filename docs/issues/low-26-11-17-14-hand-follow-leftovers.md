# Hand follower leftovers

Severity: low
Area: animation

The drawn hands' follower (`animation/hand_follow.hpp`, `resolveHandFollow`) leaves three cases where the drawn hand is not continuous or not where the follower puts it:

- [ ] (a) A stale stamp pops: a new switch stamp older than `k_hand_follow_window_ns` is not carried across (the `P - S` carry-over is skipped, only the floor runs), so the drawn hand jumps by the full change of the authored hand. Example: a predicted switch the server refuses, reconciled back to an old stamp, snaps the hand from its half-done reach to the old hold. Carrying the offset across at `now` without sub-steps would keep both the cost bound and the continuity. The test `AStaleStampWithOffsetsOnlyDecaysThem` pins the current behaviour. Decided: carry the `P - S` offset across at `now` without sub-steps, and update `AStaleStampWithOffsetsOnlyDecaysThem` to the new behaviour.
- [ ] (b) A stamp that becomes unset (entry has one, the state none) is not carried across either: the resolve sub-steps from `A(t_0)` under the new state, so a jump between the previous hand and `A(t_0)` is not absorbed. Probably only on respawn or reset, if those clear `switched_at` (unconfirmed).
- [ ] (c) A moved target can lie out of reach: the solved palm then sits up to about 180 mm from authored plus offset (chaingun M on the medium carrier; about 60 mm with chaingun S). The reach clamp is continuous, so nothing pops, but the per-frame bound holds for authored plus offset, not for the drawn palm.
