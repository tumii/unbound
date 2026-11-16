# Two tube guns can both be outgoing; one snaps to its stow

Area: arms/animation
Where: `src/unbound/animation/tube_switch.hpp` (`tubeGunPaths`, `TubeGunPaths::outgoing`)

`TubeGunPaths::outgoing` holds one gun, but two can qualify. Example on the heavy with small gun S, medium gun M and the large slot, within one switch time: S -> M, then M -> large (M kept in the hand carry, S still on its stow record), then large -> side arm or back to S. Both S (stow record) and M (put away from the carry) are now outgoing. The later slot in `k_weapon_1..4` order wins and the other drops out of every reader: it snaps to its stow, its tubes show it stowed, and `weaponOpenFraction` drops to 0. When S wins, M's put-away from the carry disappears (shown before the slot paths existed). Needs a decision: which gun wins, or a second stow role.
