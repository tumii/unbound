# Physics tests pin literals no header promises

Area: physics
Where: projectile duel test fixtures

Make physics tests express relations to tables or promises instead of pinned literals; done when each item is a relation, or the promise is stated in the owning header.
- [ ] (a) Duel fixtures retargeted to z = 1500 mm not moved back: The two duel fixtures retargeted to z = 1500 mm should be moved back; try z = 1000 when next touched. Which two is not recorded: `egoInput` (src/unbound/testing/net_test_util.hpp) and many server tests aim at z = 1500 mm.
