# Midair and physical-damage test gaps

Area: build/hygiene
Where: server smoke, surface_impact_test.cc, map_fixtures; midair tests (physics, GameHost)

Done when each item below is covered.

- [ ] (a) The server smoke's `heavy_lost <= light_lost` is always true once the Light dies, and at 100 m/s it goes through the end-pose branch, so the no-tunnelling check rests on the unit tests; crash and fall tests use literal speeds (30, 47, 50, 100 m/s) that assume `k_impact_*` stay below them; the hurt-direction test writes the 16-bit yaw quantum as literals instead of `yawToQuantum`; `map_fixtures` has no wall builder (`surface_impact_test.cc` builds one locally); `resolveAgentCollisions`' doc says "massed from suit_type" rather than naming `Suit::mass()`.
- [ ] (b) AC6 structure contact is covered only by a deployable box, not a map structure; `EventsOutDoesNotChangeTheStep` compares a few fields, not the whole `WorldState`; the self-damage-only case is tested at `hitConfirmFor` level, not through `GameHost`; `runDamageRouting` builds its expected confirm from `hitConfirmFor`, the function under test.
