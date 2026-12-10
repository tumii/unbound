# Arm weapon booths never explain the guided toggle

Area: tutorial
Where: `src/unbound/tutorial/course.hpp`/`course.cpp` `boothRaisesLaserPopup`; popup text in `src/unbound/tutorial/director.cpp` (TARGETING LASER)

The utility arm's weapon is a guided carrier (it starts unguided, the laser key toggles guided), but `boothRaisesLaserPopup` is true only for large weapon booths, so a player who picks an arm weapon in the tutorial never sees the TARGETING LASER popup that explains the toggle. Done when a k_arm_weapon booth whose weapon can be guided raises the popup (or the decision not to is recorded), and the code link is removed.
