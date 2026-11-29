# Revolver drum swap reads as a teleport at the 0.4 cut

Area: animation
Where: `src/unbound/animation/reload_hand.hpp` (`detail::revolverOldDrumCenter`, `revolverNewDrumCenter`), `src/unbound/animation/weapon_motion.hpp` (`looseReloadParts`); `generated/sv/sidearm-reloads/fall/<suit>/first/290.png` vs `300.png`

- [ ] (a) At reload progress 0.4 the old drum vanishes in mid-air (still at the bottom right of the first-person view, at shoulder height in the front view) and on the same tick a new drum appears in the empty left hand; it can read as one drum jumping to the left hand. Correct: the old drum leaves the view or drops below the hands before it is removed, and the new drum arrives from somewhere (a pouch, the belt, off-frame).
Done when no frame of the swap shows the old drum disappearing inside the view while the new one appears.
