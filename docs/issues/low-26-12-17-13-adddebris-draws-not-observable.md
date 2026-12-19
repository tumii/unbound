# addDebris draws are not observable in tests

Area: presentation (render, debris)
Where: `render/entity_effects.hpp` `addDebris`

- [ ] `addDebris` records straight into an `EntityRenderer`, which needs a GPU device, and no pure function returns its draw list (unlike `suitMeshDraws`). So which mesh table a piece draws from (female tables for a female piece) and the rest of its draw rules have no unit test. A pure `debrisMeshDraws` returning `SuitMeshDraw`s, with `addDebris` built on it, would make them testable.
Done when the debris draw choice, female tables included, is asserted by a unit test through a public function.
