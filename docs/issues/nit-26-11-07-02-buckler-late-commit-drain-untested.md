# Buckler: the late-commit drain is untested

Area: physics
Where: `src/unbound/physics/physics_world.cpp` step() passive drain

A late, back-dated deploy commit is charged the drain from the applying tick on, not for the lag ticks before it. This follows from the step() doc's `e = now - deployed_at` and `takeMelee`'s back-dated `deployed_at`, but the header does not state it and no test covers it. Done when the step() doc states it and a test pins it.
