# Buckler: a throw under a raised buckler and the late-commit drain are untested

Area: physics
Where: `src/unbound/physics/physics_world.cpp` step() passive drain; `takeArm` with `melee.locks_weapons`

Two behaviours of the raised buckler have no test. The code does both correctly by reading; done when each has a behavioural test, or the second is stated in the step() doc and pinned.

- [ ] (a) The arm throws on its own gate while the buckler is up: `takeArm` reads `melee.locks_weapons`, which is false for the buckler, but no test drives `takeArm` or a `stepWorld` throw with the buckler raised (only fire under the buckler is tested).
- [ ] (b) A late, back-dated deploy commit is charged the drain from the applying tick on, not for the lag ticks before it. This follows from the step() doc's `e = now - deployed_at` and `takeMelee`'s back-dated `deployed_at`, but the header does not state it and no test covers it.
