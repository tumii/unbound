# Tube clearance residuals

Area: arms/animation
Where: `unbound/modelling/suit/tube_arms.hpp` (`k_tube_rows`, residual list), `src/unbound/animation/tube_layout.hpp` (`measureTubeClearance`, `TubePathMeasure`), `tools/arm_layout --tubes --report`

Tube clearance is reported, not promised. Current values (`tube_switch_test` log):
- [ ] (a) Least clearance on the switch paths (`search --tubes --report`, worst over `tubeSlotGuns`, ball launcher included; measured, not promised): body light 0.0, medium 0.0, heavy small -2.7 (2 ms in), heavy medium -2.0 (148 ms out); main orbs light 12.3, medium small -1.3 (148 ms out), heavy small -53.0; heavy waist orbs small -47.6 (134 ms out), medium -22.3 mm.
- [ ] (b) Tubes into other stowed guns: medium small -48.7, medium medium -35.0, heavy small -32.7, heavy medium -31.7. Into the body: heavy medium -3.1. Into main orbs: medium small out -7.5 to -11.3, heavy small in -9.0, out down to -27. The heavy's tubes against the hanging large gun are not split per gun. DEEP's banded telescope tips show this more than the flat stripes do: a round stub out of a stowed gun's face.
- [ ] (d) Small and medium stows of one suit may overlap each other (accepted on `k_tube_rows`); no tool measures stow-against-stow depth, so the overlaps are neither listed nor asserted and can grow unnoticed. Needs a measuring report first.
- [ ] (e) The tube model's stand-in large gun is the widest one, now the boom blaster (half width 180 mm, `tubeStandInLargeGun`). Its width was admitted as "no tube clearance worse than with the mortar stand-in", since the mortar's own are already negative (down to -85 mm); the tube keys were searched with it in place.
Done when each is cleared, or accepted with its depth asserted on the table header.
