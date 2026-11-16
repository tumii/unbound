# Grenade trail covers the first-person view after a throw

Area: render-3d, effects
Where: the projectile trail draw for thrown rounds (render, effects); `throwOrigin` in `unbound/kinematics/weapon_pose.hpp`

Since the throw releases inside the first-person frame, the wide near end of the thrown round's trail is fully on screen: from release to past 150 ms a solid red cone fills most of the upper-right quadrant with its tip near the crosshair and draws over the hand (`generated/sv/throw-in-view/after/fp/{light,medium,heavy}_pitch0_first/650-800.png`). The trail itself is a wide, opaque stacked-disc cone (the same on main), and it breaks into a hard V when the round bounces (`*_pitch-45_first/760-780.png`). The hand is also hard to read at release: the frame edge cuts most of it off and the trail tints it. A corrected picture shows a thin streak that hides neither the hand nor the upper-right view. Done when the first-person trail reads as a thin streak.
