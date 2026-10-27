# Kernel-identity scenario coverage holes

Area: physics
Where: src/unbound/physics/kernel_identity_test; kernel identity scenario, ski remodel tests

Tighten the pinned kernel-identity scenario (hash may change only with an intended sim/serialization change); done when each listed state is pinned.
- [ ] (a) Kernel-identity scenario has coverage holes: The kernel-identity scenario (hash pinned in `//src/unbound/physics:kernel_identity_test`) cannot see: the 60 s `k_flag_return_default_ns` (the test sets 2 s); a proximity trigger versus a mine shot down (`mine_gone`); the shock grenade versus a shock mine row (`shock_hit`); and `mine_placed` / `mine_armed` are satisfied by the mine seeded at tick 0. Tighten the assertions so each event is distinguishable. The hash may only change with an intended simulation or snapshot-serialization change.
- [ ] (b) Ski kernel identity scenario never reaches the fade band or a costed lock: The kernel identity scenario never reaches the bearing-fade band, a costed lock or a jump from a ski lock; a bit-identical re-simulation test covers them instead, and no hash pins the new rules. Done when a scenario or hash pins the fade band, the costed lock and the jump from a lock.
