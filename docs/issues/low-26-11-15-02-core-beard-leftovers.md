# CORE beard leftovers

Area: render-3d
Where: `src/unbound/render/core_beard.hpp` (`coreBeardStrands`, the drape rule), `src/unbound/render/entity_effects.cpp` `addSuitBody`

Found by the art critic and the reviewer on the CORE chin beard (`generated/sv/core-mouth-tentacles/r1`, `r1extra`). Done when each item is fixed or decided.

- [ ] (a) Decide: looking up, the free strands stand out as a straight brush leaning forward (about 45 degrees from plumb at full up) instead of hanging toward world-down; the rest direction is fixed to the chest. Change the drape rule, or accept it until a beard swing.
- [ ] (b) Decide: the heavy's beard is 116 mm (the plan's decision was about 200 mm lying on the upper chest), shortened so its tips end above the heavy's translucent chest dome; it reads as a collar, the class step only in count and ring. A full length needs the strands to drape over the dome.
- [ ] (c) At 40 to 49 degrees down two or three thick strands near the shoulder show as pinched, S-bent lumps (`r1/heavy_downfull_quarter`, `r1extra/sweep_heavy/7190.png`); check when the chin no longer enters the chest.
- [ ] (d) The beard draw rule in `addSuitBody` (mesh model, `k_twin_domes` only, gated by the projected root radius) has no test: no test captures `EntityRenderer` draws.
