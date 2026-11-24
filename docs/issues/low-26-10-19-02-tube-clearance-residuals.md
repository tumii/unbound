# Tube clearance residuals

Area: arms/animation
Where: `unbound/modelling/suit/tube_arms.hpp` (`k_tube_rows`, residual list), `src/unbound/animation/tube_layout.hpp` (`measureTubeClearance`, `TubePathMeasure`), `tools/arm_layout --tubes --report`

Tube clearance is reported, not promised. Current values (`tube_switch_test` log):
- [ ] (a) Least clearance on the switch paths (`search --tubes --report`, worst over `tubeSlotGuns`, ball launcher included; measured, not promised): body light 0.0, medium 0.0, heavy small -2.7 (2 ms in), heavy medium -1.3 (2 ms in); main orbs light 29.0 (2 ms in), medium small 0.0, heavy small -42.7 (2 ms in); heavy waist orbs small -1.2 (20 ms in), medium -22.3 (28 ms in) mm.
- [ ] (b) Tubes into other stowed guns: medium small -39.5, medium medium in -26.2, out -52.2, heavy small -34.7, heavy medium in -22.0, out -30.9. Into the body: light -31, medium -36, heavy -40 on every path: the roots start 8 mm inside the core back and inside the undrawn `k_backpack` landmark, which `suitCoreBody` includes; not split per part, P-REN-59 confirms no tube pops through the torso. Into main orbs: light small out -23.0, medium small out -30.8, heavy small in -5.7, out -16.3. The heavy's tubes against the hanging large gun are not split per gun. DEEP's banded telescope tips show this more than the flat stripes do: a round stub out of a stowed gun's face.
- [ ] (d) Small and medium stows of one suit may overlap each other (accepted on `k_tube_rows`); no tool measures stow-against-stow depth, so the overlaps are neither listed nor asserted and can grow unnoticed. Needs a measuring report first.
- [ ] (e) The tube model's stand-in large gun is the widest one, now the boom blaster (half width 180 mm, `tubeStandInLargeGun`). Its width was admitted as "no tube clearance worse than with the mortar stand-in", since the mortar's own are already negative (down to -85 mm); the tube keys were searched with it in place.
- [ ] (f) Tubes on the switch paths with the roots inside the ridge (probe figures, light / medium small / medium medium / heavy small / heavy medium; measured, not promised): against the core body least -15.0 / -8.8 / -27.5 / -5.2 / -32.5, against the main orbs -18.9 / -43.1 / +78.2 / -53.9 / +65.0 mm.
Done when each is cleared, or accepted with its depth asserted on the table header.
