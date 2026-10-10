# Fix slot-switch progress and suit-table comments

Area: docs
Where: src/unbound/physics/pose/weapon_progress.hpp:28-31 (slotSwitchProgress); physics_world.hpp:250, loadout.hpp:200, weapon_progress.hpp:33, state.hpp:171

Done when the comments state the exact conditions below.

- [ ] (a) The Doxygen says progress reaches 1 "on exactly the first tick the switch gate admits a fire"; that holds only when the stamp is on a tick, no larger fire cooldown is pending and the slot is not melee. Precise statement: 1 at the first tick at or after `switched_at + slotSwitchDuration(...)`, when the switch part of the gate lifts; also `d` is read from the loadout at `now`, the gate's from the switch tick (equal unless the loadout changes mid-switch).
- [ ] (b) Comments copy the suit table's numbers (20 ms, 150 ms) in `physics_world.hpp:250`, `loadout.hpp:200`, `weapon_progress.hpp:33`; refer to the table instead. `state.hpp:171` and `loadout.hpp` say a slot "holds" the side-arm carrier (inverted).
