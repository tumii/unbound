# Flag throw and palette test nits

Area: tests
Where: `src/unbound/server/game_server_test.cc` `ThrowingTheFlagFiresAFlagDroppedMatchEventWithDetailOne`; the palette tests

Done when each item below is fixed.

- [ ] (b) `ThrowingTheFlagFires...` drives the throw with `k_arm_spinup_ns` / `k_arm_throw_swing_ns`; the palette tests depend on the float-to-byte truncation.
