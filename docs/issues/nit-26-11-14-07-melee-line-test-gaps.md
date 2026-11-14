# Melee line: test gaps and the authored swing look

Area: physics, tests
Where: `src/unbound/physics/melee_line_test.cc`, `src/unbound/physics/melee_line.cpp` (`meleeLineClear` origin), `src/unbound/physics/melee_step.cpp` (late and in-time authored swings)

- (a) The `stepWorld` smoke moves the target round the wall by editing `WorldState`, not by walking it.
- (b) No test checks that a swing refused by the line gives no overcharge; the refusal sits before every effect, so this is coverage only.
- (c) The line's origin uses this tick's view look (`speedLanceAxis`), the swing uses the latched swing look; on a late or in-time authored swing the two can differ. The origin is clamped into the attacker's capsule, so the error is bounded to the body; not measured in play.
- (d) On a level look the lance butt lies inside the capsule for every suit, so the clamp only acts on steep looks; the clamp test sweeps the pitch to reach it.

Done when (a) to (c) are covered or consciously dropped.
