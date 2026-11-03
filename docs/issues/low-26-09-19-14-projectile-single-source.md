# Single source of truth for projectile and payload numbers

Area: weapons
Where: src/unbound/physics/projectile.hpp, unbound/common/weapon/projectile_properties.hpp, projectile_test, MortarShellTest.MatchesChosenConstants; src/unbound/physics/projectile.hpp; unbound/state/deployable.hpp (DeployableState), mine blast; DeployableState::payload

Single source of truth for projectile and payload numbers. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Two (three) sources for projectile numbers: Each projectile kind's numbers are authored in its entity class in `physics/projectile.hpp` (e.g. `MortarShell`) AND copied into `unbound/common/weapon/projectile_properties.hpp`'s constexpr table; `projectile_test` pins that they agree, and `MortarShellTest.MatchesChosenConstants` pins the literals a third time. A tuning pass has to edit all three or main goes red. Make the table the one authored source (entity classes read it) and drop the literal-pinning test. Also: any damage or cooldown tune on a rated row must keep `weapon_rating_test`'s +-15 % band, and a barrel-radius tune must regrow the chaingun envelopes.
- [ ] (b) GrenadeProjectile/MortarShell CRTP constants copy k_explosion_extensions: `GrenadeProjectile`/`MortarShell` CRTP constants copy `k_explosion_extensions` values (only tests read them). Remove the copies or derive them from the table. Related: relations of AC3 live in prose on `k_explosion_extensions`; a static_assert would carry them.
- [ ] (c) Placed ground mine blast reads the hover-mine row: A placed ground mine's blast reads the hover-mine row of its payload; the rows are equal today. If they ever differ, `DeployableState` needs a sim-side placed/hover field (`mine_hovers` is only a render hint). Add the field or pin the equality with a test.
- [ ] (e) Mine deployable payload should come from its weapon: A mine deployable should take its payload from its weapon instead of the separate `DeployableState::payload` field.
