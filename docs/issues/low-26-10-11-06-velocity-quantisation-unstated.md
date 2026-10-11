# step(): how the authoritative velocity is quantised is unstated

Area: physics
Where: src/unbound/physics/state.hpp (`PlayerState::velocity`), src/unbound/physics/physics_world.hpp (`step()` dash clause), src/unbound/physics/physics_world_test.cc (`expectDashFromRestMatchesTheSuit`)

`PlayerState::velocity` is integer mm/s (`ExactSpeed`), and `step()` says a dash "adds `dashImpulse(suit, up)`", but no header says how the added double impulse is rounded into whole mm/s. A test can find the one-quantum overshoot (medium: 15210 mm/s against an impulse that prints as 15.21 m/s) only by observation, so the dash test's upper bound is `dashImpulse + 1 mm/s`. Done when `step()` (or the velocity field) documents the rounding rule for impulses and the dash test's bound follows from it.
