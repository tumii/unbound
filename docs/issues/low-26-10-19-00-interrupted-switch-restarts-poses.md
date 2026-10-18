# Interrupted switch restarts the guns' poses

Area: arms/animation
Where: `src/unbound/animation/tube_switch.hpp` (`tubeSwitchPosesAt`), `unbound/state/agent_presentation.hpp` (`previous_slot`)

A switch interrupted by another switch starts the outgoing gun from its held pose, not from where the interrupted path left it, and the gun that was mid-put-away snaps to its stow (neither incoming nor outgoing any more). The tube plan asked for the new paths to start from the current poses. Continuing would need the earlier switch in `AgentPresentation`, which replays carry (a replay format change).
Done when an interrupted switch continues from the current poses with no jump, or the jump is accepted on the header.
