# Torso chevron lips and wing ends read poorly from above and far

Area: render-3d
Where: `src/unbound/render/suit_mesh.hpp` (`buildSuitMeshes`, the seated chevrons: the lap rule, the lit band `min(6 mm, h/3)`, the bevel rise `chevronLipRise`), `src/unbound/render/plate_mesh.hpp` (`k_chevron_lip_rise_mm`); shots in `generated/sv/deep-plate-seams/r2/`, older ones `generated/sv/armor-6-chest/`

Art review of the torso cascades. Head-on at 1.5 m and 3 m the lips are thin unbroken lines and nothing blooms. Done when each item is fixed or accepted.

- [ ] (a) [arms, from above] The chest's and abdomen's dashes are gone. Far pauldrons still break into 1 px dashes at grazing angles (`above_medium`, `above_light`), the medium's outermost pauldron arc dots at 80 degrees, the heavy's upper arm shows a short dotted arc head-on (`r2/closeup/heavy_1280x720`), and tasset rims show a short dotted hairline head-on. Judge in motion at P-REN-48.
- [ ] (b) [lip, 50 m] The thin lines break into isolated white pixels on the medium's and heavy's chests (`r2/lineup/mesh_1280x720_50000`); settle in motion whether they blink. Not worse than before in the stills (`r2/lineup/mesh_1280x720_50000`), but a sub-pixel pan rearranges the lit pixels completely (`far/medium_0`, `far/medium_25`); no DEEP heavy or light was shot at 50 m because the lineup's bots carry no team. At 5 m head-on chest lines are dashed and thigh lines slightly more dotted.
- [ ] (c) [wing ends] Each lower chevron's top edge stands out over the one above (the lap rule, at least about 1.3t), so the wing ends form a sawtooth; from above and the side the lit lips make it a white comb (`r2/torso/*/shoulder_top`, `r2/extra/heavy/look89_side`). A tapered lift toward the wing ends is a design decision.
- [ ] (d) [head-on, three-quarter] Between the lines the plates read as one flat sheet; the step does not show under each lip.
- [ ] (e) [abdomen to pelvis, accepted for now] At 65 degrees at 1.5 m the last abdomen line and the first pelvis line fuse into a 4-5 px bar, with about six 1 px pinholes on the medium (`r2/sweep/medium_65`, `heavy_65`); where it starts between 45 and 65 is unshot. At 72 the medium is a line short there, at 80 its abdomen breaks into dashes of 8-14 px (`r2/sweep/medium_72`, `medium_80`). Accepted by the developer for this release of the bevel: a corrected picture keeps two thin lines with dark plate between them.
- [ ] (f) [abdomen] A dotted grey hairline along the abdomen's first (unlit) chevron edge just under the breastplate (`r2/torso/medium/front_1m5`).
- [ ] (g) [taste, straps from above] The straps read as low-poly faceted bands (`generated/sv/armor-5-pack/strap/*/post_top`).
