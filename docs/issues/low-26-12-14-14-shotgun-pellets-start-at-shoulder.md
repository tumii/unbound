# Shotgun pellet tracers start at the shoulder, not the muzzle

Area: render-3d
Where: `src/unbound/render/entity_visual_tuning.hpp` `usesConeTracer`; the bullet tracers' start point (aim origin) against the held weapon's muzzle

In a slowed third-person view of a heavy firing the shotgun, the yellow pellet tracers start at the left shoulder beside the stowed weapons, not at the muzzle of the shotgun in the right hand (video 10 `c1d` raw frames 150–152, art critic).
Done when, on a recapture of `c1d`, the pellet tracers visibly leave the held shotgun's muzzle in third person.
