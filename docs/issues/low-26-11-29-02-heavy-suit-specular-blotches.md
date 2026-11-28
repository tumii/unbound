# Heavy suit: large white specular blotches on chest, shoulder and knees

Area: render
Where: `src/unbound/render/entity_lighting.hpp` (the lit colour of `shaders/entity.frag`, `tone_specular`); heavy suit mesh material; e.g. `generated/sv/sidearm-reload-pose/heavy/pistol/p-70/frontleft/430.png`, `.../close1080/430.png`

- [ ] (a) Every heavy frame of the scene viewer shows large white specular patches on the chest, shoulder and knees that read as a lighting or material artifact, not a design (art critic, medium confidence). Light and medium do not show them.
Done when the heavy's highlights are no larger or brighter than the light's and medium's under the same light.
