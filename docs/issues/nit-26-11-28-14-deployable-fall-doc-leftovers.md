# Deployable fall: header and test leftovers

Area: physics
Where: `src/unbound/physics/deployable_fall.hpp`, `src/unbound/physics/world_state.hpp`, `src/unbound/physics/deployable_step_test.cc`

- [ ] (a) The `stepDeployableFall` rounding sentence does not say that when all eight whole-mm corners are blocked (a centre that starts inside solid) the plain rounding is kept; only the .cpp says so.
- [ ] (b) The mine-chain `\detail` in `world_state.hpp` leaves "through" alone on a line before `applyExplosionForce` (unreflowed).
- [ ] (c) `NoLayerAndNoStructureKeepsTheFeetHeight` overlaps `NoLayerAndNoStructureFalls`; its name describes the old fallback rule.
- [ ] (d) The horizontal blocked-move rule tries y from where the x try left the centre, not from the current centre as the plan said; header and code agree. Planner's to confirm.
