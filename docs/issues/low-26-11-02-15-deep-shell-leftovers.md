# DEEP shell leftovers

Area: render-3d, suits
Where: `src/unbound/render/suit_mesh.hpp` (`buildSuitMeshes` shell clauses), `src/unbound/render/suit_mesh.cpp` `chestShell`, `src/unbound/render/plate_mesh.hpp` `buildShellPlate`; shots in `generated/sv/deep-heavy-shells/r2/`, `r1/`

Art and review leftovers of the heavy's shells. Done when each item is fixed or accepted.

- [ ] (a) [ankle, stride, artifact] At toe-off the shin shell's lower end runs over the boot shell and the two lit rims cross (`r2/ankle_close/700.png`, `850.png`, `r2/stride_side/700.png`). Two rigid plates at a flexing ankle; strictly a clip the plan does not accept. Merged with it open: judge at P-REN-51. A corrected picture has the shin's lower edge stop short of the boot through the stride.
- [ ] (b) [chest shape, decide] From the front the chest shell reads as a bent rectangle or an open book rather than one curved chevron: dipped top edge, parallel bottom edge, tall straight sides (`r2/front_3m/100.png`).
- [ ] (c) [shoulder rim] Saw-tooth notches at the shoulder rim's lower edge, on both shoulders in the front view, probably scale tips in front of the lit inner edge or clipping (`r2/front_3m_1080/100.png`, `r1/low_front/100.png`).
- [ ] (d) [first person] Looking down 60 degrees with `self_view high`, bright strips about 24 by 190 px in each lower corner, the largest bright shapes on screen (`r1/first_person/900.png`). Level sights are clear.
- [ ] (e) [from directly above, taste] The chest's top and bottom rims stack into a nearly solid bar (`r1/above_80/100.png`).
- [ ] (f) [side, taste] The shin rim is 4-5 px from the side, about three times the chevrons, the loudest line on the suit from there (`r2/side_3m/100.png`); close up the 12 mm rim reads as a stroke, not a thin line.
- [ ] (g) [contract] `buildShellPlate` checks chords on the unrefined grid, but the column pass runs on interpolated rows, whose chords can be shorter, so a point can overshoot the next column; unreachable on shipped plates. `suit_mesh.hpp`'s glow clause says the shortest grid chord where the shin caps by row chords only; `plate_mesh.hpp` still says the outline is at most `rim_band_mm` wide from the front; `entity_shader_uniforms.hpp` has no ember sentence.
- [ ] (i) [heavy trim, glow] Thick white bands on the shoulder and shin shells read far stronger than a small glow (`generated/sv/pack-ridge-shape/deep/heavy/bare/back/100.png`).
- [ ] (j) [heavy calf rims, readability] Long bright white lines along the calf rims are the brightest thing on the suit from behind at 5 m (`generated/sv/pack-ridge-armour/extra/deep_heavy_back_5000/100.png`).
- [ ] (h) [tests] `plate_mesh_test.cc` has no direct test of `rim_side_band_mm` (the `cols == 2` branch is untested); the shin branch of `EveryShellsRimHoldsItsChordCap` does not prove the wide band is on the sides; the ember bloom bound in `merc_armour_mesh_test.cc` cannot fail; `EntityVertexShaderTest` reads past `npos` if a constant is renamed.
