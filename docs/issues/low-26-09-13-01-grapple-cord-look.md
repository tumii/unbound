# Fix grapple cord visibility, origin and colour

Area: render-3d
Where: src/unbound/render/entity_effects.hpp `addGrappleLine`; src/unbound/render/visuals.hpp `k_grapple_line_color`, `k_grapple_hook_color`

Grapple rope rendering. Done when each item below is fixed or confirmed no longer reproducing.

- [ ] (a) [legibility] The 1 px cord nearly vanishes against a grey pole in third and first person (`generated/sv/grapple-rope/pole_light_third/s/1600.png`); the attached pale-pink hook head is low contrast on light grey (`critic/r2_attached/s/950.png`); long first-person legs show faint 1 px beads where the cord pieces join (`r3/first_sub/s/950.png`, 4x zoom). A minimum on-screen cord width and a stronger head would help competitive play.
- [ ] (b) [first-person origin] In first person the rope starts in mid-air between the crosshair and the launcher (`r3/first_box/s/720.png`, and while the launcher is stowed off-screen at 1300), likely because the launcher's front face lies inside the near-clip push. Third person is correct.
- [ ] (c) [colour] Rope, hook head, launcher, aim dot, the HUD grapple row and the rubber patch share one magenta family, in neither faction palette, with no per-player colour: a rope over a rubber patch disappears and an enemy's rope looks like your own. Route through the colour roles (team, override).
