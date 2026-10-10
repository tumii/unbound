# Fix grapple cord visibility, origin and colour

Area: render-3d
Where: grapple cord; grapple cord drawing; grapple cord colour (about 200,40,165); grapple fly-off

Grapple cord rendering. Done when each item below is fixed or confirmed no longer reproducing.

- [ ] (a) [grapple cord] Once the pull ends at contact the whole cord is 2-3 px inside the arm cluster - you cannot see you are still hooked; a hook head or taut/slack look is wanted. From the near side the cord appears to leave the torso, not the arm.
- [ ] (b) [grapple cord drawing] The cord's player end is the arm hand behind the body, so the cord runs through the torso and the retracting hook is swallowed by the chest, and the player end whips with the throw follow-through. The weapon-presentation work was to move the end to a muzzle; verify whether it still reproduces.
- [ ] (c) [grapple cord colour (about 200,40,165)] All three cord states share one hard-coded magenta (about 200,40,165, in neither faction palette) with no per-player colour hook. Route through the colour roles.
- [ ] (d) [grapple fly-off] The fly-off is a rigid 40 m segment sliding away - a trailing, shortening rope would read as a rope (taste). No real-map contrast shot was judged (`miss_sky_map/` exists, unjudged).
