# Deployable fall: horizontal blocked-move rule to confirm

Area: physics
Where: `src/unbound/physics/deployable_fall.hpp` (`stepDeployableFall`)

- [ ] (d) The horizontal blocked-move rule tries y from where the x try left the centre, not from the current centre as the plan said; header and code agree and it is tested. Planner's to confirm: keep the current rule (recommended) or switch to trying y from the current centre.
