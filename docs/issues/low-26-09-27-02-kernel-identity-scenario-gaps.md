# Kernel-identity scenario coverage holes

Area: physics
Where: src/unbound/physics/kernel_identity_test; kernel identity scenario, ski remodel tests

Tighten the pinned kernel-identity scenario (hash may change only with an intended sim/serialization change); done when each listed state is pinned.
- [ ] (a) Kernel-identity scenario has coverage holes: The kernel-identity scenario (hash pinned in `//src/unbound/physics:kernel_identity_test`) cannot see: the 60 s `k_flag_return_default_ns` (the test sets 2 s); a proximity trigger versus a mine shot down (`mine_gone`); the shock grenade versus a shock mine row (`shock_hit`); and `mine_armed` is satisfied by the mine seeded at tick 0. Tighten the assertions so each event is distinguishable. The hash may only change with an intended simulation or snapshot-serialization change.
- [ ] (b) No scenario reaches the ballistic aim: guided carriers start unguided and no scenario presses the laser, so `ballisticAimApplies` is false throughout and the solver (`ballisticLaunch`, fuse cap, out-of-reach pick) is outside the hash. Done when a guided, laser-warm heavy fires a gravity weapon in the scenario.
