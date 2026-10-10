# landingHitpoints no-cost promise and overflow

Area: physics
Where: `landingHitpoints`; `StraightDropAtJumpSpeedCostsNoArmorOrShield`, `SkiIntoAWallAtTwentyDegreesCostsNothing`, `TenSecondsOfEverydayMovement...`; `landingHitpoints`

Done when the promise is stated and tested and overflow is saturated/asserted.
- [ ] (a) Three landing tests pass only because landingHitpoints rounds small removals to 0: These tests hold only because `landingHitpoints`' floor rounds a small removal to 0 for today's armor values, not by a promise: `StraightDropAtJumpSpeedCostsNoArmorOrShield`, `SkiIntoAWallAtTwentyDegreesCostsNothing`, and the flat half of `TenSecondsOfEverydayMovement...`. Done when the no-cost promise is stated in the header (a dead zone or explicit threshold) and the tests assert that.
- [ ] (b) landingHitpoints overflows int32 above ~1.5 km/s: `landingHitpoints` overflows `int32` above ~1.5 km/s (unreachable in play). Done when it saturates or a precondition is asserted.
