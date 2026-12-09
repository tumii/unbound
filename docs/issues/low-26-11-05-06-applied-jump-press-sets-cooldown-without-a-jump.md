# In an applied step, a pressed jump sets the jump cooldown even when no jump is admitted

Area: physics
Where: `src/unbound/physics/agent_drive.cpp` (`takeJumps`: `new_jump_cooldown` starts from `jump_rising_edge`, computed from `input.intents.jump_pressed`, before the authored branch)

`takeJumps` computes the decided rising edge (grounded, `jump_pressed`, gate open) and starts the new cooldown at `k_jump_min_interval` when it holds, before it knows whether the step decides or applies. In an applied step (`authored.applying()`, the authored list may be empty or hold no jump) the decided jump is not performed, yet the cooldown is still reset to the full interval whenever the controls carry a pressed jump that the gate would allow. Found by a contract test: an empty authored list with `jump_pressed`, grounded and cooldown 0 returns no jump and a cooldown of `k_jump_min_interval`.

Unverified whether this matters in play: if an applying host receives controls with `jump_pressed` but no admitted jump action (a refused or lost action), its cooldown runs while the client's does not, and a following in-time jump may be refused on the host. The behaviour predates the move into `agent_drive`; the kernel identity hash pins it.

Done when either the cooldown in an applied step changes only through an admitted jump (with the kernel hash re-pinned on purpose), or the current rule is confirmed as intended and documented as such on `takeJumps`.

Decided (plan-sized): only an admitted jump sets the cooldown; re-pin the kernel hash on purpose.
