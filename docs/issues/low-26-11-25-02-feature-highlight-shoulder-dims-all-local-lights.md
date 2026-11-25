# Rocks and cliffs dim every local light, not only a crystal's

Area: render-3d (feature meshes)
Where: `src/unbound/render/shaders/structure.frag`, the highlight shoulder in the feature branch

The shoulder that keeps a crystal's light from clipping the cliff eases every local light on rock and cliff draws towards a 0.82 ceiling: explosions, projectiles and thrusters light the terrain beside a rock at full strength while the rock stays dimmer, and a fragment already at the ceiling from the scene light takes no extra brightness at all. The comment says "(beside a crystal)". Accepted for now as a deviation from the plan's "local lights unchanged".
Done when gameplay lights shade features like the terrain beside them, or the developer accepts the look (P-MAP-90).
