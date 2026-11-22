# Shadow edges stair-step under far cameras

Area: render
Where: the terrain shadow map (texel size against far free and top-view cameras)

Far free cameras show shadow edges in steps of about 20 px: `katabatic_t2` from world (0, -300, 600) m looking at the centre (x 700..760, y 380..640 at 1280x720), and the right-hand shadow boundary from 120 m and 220 m. Shadow-map texel aliasing, not terrain relief; the authored-relief explanation that closed the overview faceting report covers the diamond facets only.

Done when shadow edges in a 600 m free view of `katabatic_t2` read smooth at 720p (no visible steps), with near shadows unchanged.
