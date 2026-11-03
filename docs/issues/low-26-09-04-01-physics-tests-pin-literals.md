# Physics tests pin literals no header promises

Area: physics
Where: projectile duel test fixtures; physics tests (dash speed, dash count, swap-back); unbound/game/loadout_test.cc; CapsuleCenterUpKnownValues (src/unbound/render/suit_render_test.cc); StictionConstantsTest

Make physics tests express relations to tables or promises instead of pinned literals; done when each item is a relation, or the promise is stated in the owning header.
- [ ] (a) Duel fixtures retargeted to z = 1500 mm not moved back: The two duel fixtures retargeted to z = 1500 mm should be moved back; try z = 1000 when next touched.
- [ ] (b) Dash and weapon-swap tests pin values no header promises: Three tests assert facts no header states: the 0.9x..1.0x dash-speed tolerance, "light affords exactly three dashes", and the swap-back tests that assume a weapon switch completes within 2x `magazine_reload`. Either state the promise (dash speed tolerance, dash count, switch delay) in the owning headers or relax the tests to what is promised.
- [ ] (c) Suit tests pin literals and hand-picked tolerances: Tests that still pin literals: `weaponPositionCount` == 2/3/4 (`unbound/game/loadout_test.cc`), `CapsuleCenterUpKnownValues` (900/1000/1100, `render/suit_render_test.cc`), `StictionConstantsTest`, `GroundFrictionCoeffStaysClose...` (0.1/s), and `ThrustAccelDecreasesWithSuitWeight` (an ordering no header promises). Express them as relations to the tables or add the promise to a header.
