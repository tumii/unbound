# CORE beard leftovers

Area: render-3d
Where: `src/unbound/render/core_beard.hpp` (`coreBeardStrands`, the drape rule), `src/unbound/render/entity_effects.cpp` `addSuitBody`

Found by the art critic and the reviewer on the CORE chin beard (`generated/sv/core-mouth-tentacles/r1`, `r1extra`). Done when each item is fixed or decided.

- [ ] (c) At 40 to 49 degrees down two or three thick strands near the shoulder show as pinched, S-bent lumps (`r1/heavy_downfull_quarter`, `r1extra/sweep_heavy/7190.png`); check when the chin no longer enters the chest.
- [ ] (d) The beard draw rule in `addSuitBody` (mesh model, `k_twin_domes` only, gated by the projected root radius) has no test: no test captures `EntityRenderer` draws.
