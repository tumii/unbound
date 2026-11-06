# The hand fire gate does not refuse the melee slot's weapon

Area: physics
Where: `src/unbound/physics/hand_weapons.cpp` (`takeFire`: the deciding and in-time fire gate has no `weapon::projectile` check; the late path has one)

The deciding and in-time fire paths of `takeFire` admit a fire whenever the slot's magazine, cooldown, energy and the melee lock allow it; they never ask whether the current weapon fires rounds. The late path does (`fires_rounds`). Likely reachable on a deciding step: fire pressed with the melee slot equipped while the melee cooldown still runs after a swing has ended, so the melee commit is refused, nothing locks the weapons, and the melee slot's own `cooldown_remaining` can be 0. On that tick `fire_requested` is set with `fired_weapon = k_melee`, a `k_fire` action is recorded, and `world_step.cpp` builds a launch basis for it. Found by review from code (medium-low confidence); not traced what the projectile spawn does with `k_melee`.

Done when a trace or test shows what a `k_sword` fire produces, and the deciding and in-time gates refuse a weapon that fires no rounds (kernel hash re-pinned on purpose) or the current rule is confirmed harmless and documented on `takeFire`.
