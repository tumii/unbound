# Own tracers barely visible in first person

Area: render-3d
Where: `src/unbound/render/renderer3d_impl.cpp` own tracer draw

Seen in scene-viewer shots (heavy chaingun L, `fire_hold`, 1280x720), probably pre-existing. In first person the player's own tracer stream shows only as a small tick near the crosshair and nothing from the barrels at level and +60 aim; at -60 no tracer shows at all. From the side the tracers start at the drawn muzzle. Done when a player sees their own fire leave the gun in first person.

Also in video 08's `c3b_pov` (guided grenade launcher, first person): each round enters from the upper-right frame edge as a large yellow blob with its trail, not from the drawn launcher at the lower left, and at raw 2100 and 5000 it is the brightest thing on screen, pulling the eye from the burst (art critic).

Also the railgun in first person (`c3c_pov`): slug 2's trail enters from beyond the top-right corner as a white wedge wider than the drawn gun, the brightest thing on screen for about 0.5 s; slug 1's trail lingers after the jump as a line rising from the bottom edge (art critic).
