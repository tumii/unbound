# Held fire with a level view ignores the aim point's height after the first shot

Area: physics, weapons
Where: suspected `src/unbound/physics/physics_world.cpp` `heldInput` and the launch basis in `src/unbound/physics/action_gate.cpp` (unverified)

Seen while building a stepWorld harness: a shooter holding fire with `aim_target` at a target's capsule centre but `view_pitch` level fired the first round at the aim point and every later round level, hitting a heavy's head. Setting the view pitch toward the target as well made every round follow the aim point. Not reproduced in play; a client normally sends a view pitch consistent with its aim point, so it may only matter for bots or scripted input.

Done when it is known which input a repeated shot's launch direction comes from, and either the first and later shots agree (pinned by a test) or the rule is documented on `PlayerControls`.
