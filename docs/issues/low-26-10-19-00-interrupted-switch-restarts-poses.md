# Interrupted switch restarts the hand carry's poses

Area: arms/animation
Where: `src/unbound/animation/hand_carry.hpp` (`handCarryBox`), `src/unbound/animation/tube_switch.hpp` (`tubeGunPaths`, `tubeSwitchPoses`), `unbound/kinematics/hand_carry_slot.hpp` (`carryPutAwaySlot`)

A switch that interrupts another restarts the hand-carry paths. A gun lowering into, kept in, raised out of or put away from the hand carry has no `slot_paths` record, so an interrupting switch starts its path again from its end. A gun put away from the carry is at its stow from the interrupting stamp (a jump). Tube-stowed guns on their draw and stow paths carry on from where they are.
Done when an interrupted carry path continues from the current pose, or the jump is accepted on the header.
