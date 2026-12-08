# Melee line: test gaps and the authored swing look

Area: physics, tests
Where: `src/unbound/physics/melee_line.cpp` (`meleeLineClear` origin), `src/unbound/physics/melee_step.cpp` (late and in-time authored swings)

- (c) The line's origin uses this tick's view look (`speedLanceAxis`), the swing uses the latched swing look; on a late or in-time authored swing the two can differ. The origin is clamped into the attacker's capsule, so the error is bounded to the body; not measured in play.
- (d) On a level look the lance butt lies inside the capsule for every suit, so the clamp only acts on steep looks; the clamp test sweeps the pitch to reach it.

Done when (c) is covered or consciously dropped.
