# Buckler view dome: an unused per-tone draw path

Area: render
Where: `src/unbound/render/entity_effects.cpp` `addBucklerViewDome`; `src/unbound/render/entity_renderer.cpp` `addTranslucentHemisphere`; `src/unbound/render/hemisphere_mesh.hpp`

From the art review and code review of the buckler's projector and dome (shots: `generated/sv/buckler-5b-dome/`, scripts `tools/scene_viewer/scenes/buckler_b_dome.sh`, `generated/sv/buckler-5b-dome/extra.sh`, `extra2.sh`). Done when each item is fixed or accepted.

- [ ] (b) `addTranslucentHemisphere` keeps the mesh's four tone bands and a per-tone palette, but the outside dome and the projector pass four equal colours and the view dome passes the ramp's four anchors to `addTranslucentHemisphereRamp`, so the per-tone band colours, `addTranslucentHemisphereBand` and `bucklerViewDomeBandAlpha` (`entity_effects.hpp`) have no production use. Simplify or keep for a later banded effect.
- [ ] (c) Two comments still name `bucklerViewDomeBandAlpha` as the drawn ramp: `entity_visual_tuning.hpp` (`k_buckler_view_dome_alphas`, "the anchors of the ramp `bucklerViewDomeBandAlpha` draws") and `entity_effects.hpp` (`bucklerViewDomePalette`, "ramp anchors `bucklerViewDomeBandAlpha` reads"); the drawn ramp is `bucklerViewDomeRampAlpha`, mirrored by `entity.frag`'s `k_view_ramp` branch.
