# Buckler view dome: faint residual steps and an unused per-tone draw path

Area: render
Where: `src/unbound/render/entity_effects.cpp` `addBucklerViewDome`; `src/unbound/render/entity_renderer.cpp` `addTranslucentHemisphere`; `src/unbound/render/hemisphere_mesh.hpp`

From the art review and code review of the buckler's projector and dome (shots: `generated/sv/buckler-5b-dome/`, scripts `tools/scene_viewer/scenes/buckler_b_dome.sh`, `generated/sv/buckler-5b-dome/extra.sh`, `extra2.sh`). Done when each item is fixed or accepted.

- [ ] (a) The first-person view dome is 18 flat 5-degree bands; on the dark sky the tint steps by about 2/255 per band every 65 to 100 px at 720p (`r2/medium/first_none/400.png`), which can read as very faint rings. A per-fragment ramp (a camera-direction term in `entity.frag`) would remove the steps; P-WPN-71 asks whether they show in play.
- [ ] (b) `addTranslucentHemisphere` keeps the mesh's four tone bands and a per-tone palette, but every caller (outside dome, projector) passes four equal colours since the view dome draws per ring band; the per-tone path and `k_buckler_view_dome_alphas`' role as band colours have no production use beyond being the ramp's anchors. Simplify or keep for a later banded effect.
