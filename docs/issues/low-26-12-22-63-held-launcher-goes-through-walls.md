# The held launcher goes through walls

Area: animation
Where: `src/unbound/animation/grapple_pose.hpp`; the hand and launcher pose it is given

Beside a wall the drawn launcher stands up to about a metre from the body's centre, inside the wall, and the rope ends there: hanging pressed against the outside of a half pipe, the rope vanishes into its wall.
While the launcher is in or within 15 mm of a solid, the bends of the simulation's rope are drawn (`launcherGrapple`), whose last stretch cuts through a curved wall: about 2 m of rope can be hidden with the launcher only 80 mm deep, and it appears in one frame when the launcher comes free.
Related: 26-12-11-27 (whether held guns turn near a wall).
Done when the drawn launcher stays out of solids, or the developer accepts it.
