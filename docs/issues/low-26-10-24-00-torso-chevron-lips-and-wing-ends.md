# Torso chevron lips and wing ends read poorly from above and far

Area: render-3d
Where: `src/unbound/render/suit_mesh.hpp` (`buildSuitMeshes`, chest and abdomen cascades: the lap rule, the lit band `min(6 mm, h/3)` and the lit inner 0.3 of the step), `src/unbound/render/plate_mesh.cpp` (the `lip_share` split of row 0's edge face); shots in `generated/sv/armor-6-chest/r2/`

Art review of the torso cascades. Head-on at 1.5 m and 3 m the lips are thin unbroken lines and nothing blooms. Done when each item is fixed or accepted.

- [ ] (a) [lip, from above and oblique] A 1 px white line along the lit band's outer edge, broken into dashes every 2-3 px (`r2/extra/heavy/strap_front`, `r2/extra/medium/strap_front`, far wings in `r2/extra/*/chest_three_quarter`). Likely cause: the step's lit strip is only 0.3t deep (1.8-3 mm) and is separated from the lit front band by the step's unlit outer 0.7t, so from above it is its own sub-pixel line. A blocker if it shimmers in motion (P-REN-05).
- [ ] (b) [lip, 50 m] The thin lines break into isolated white pixels on the medium's and heavy's chests (`r2/lineup/mesh_1280x720_50000`); settle in motion whether they blink.
- [ ] (c) [wing ends] Each lower chevron's top edge stands out over the one above (the lap rule, at least about 1.3t), so the wing ends form a sawtooth; from above and the side the lit lips make it a white comb (`r2/torso/*/shoulder_top`, `r2/extra/heavy/look89_side`). A tapered lift toward the wing ends is a design decision.
- [ ] (d) [head-on, three-quarter] Between the lines the plates read as one flat sheet; the step does not show under each lip.
- [ ] (e) [taste, heavy from above] The heavy's lips still read as a 5-10 px bar from an elevated view.
- [ ] (f) [abdomen] A dotted grey hairline along the abdomen's first (unlit) chevron edge just under the breastplate (`r2/torso/medium/front_1m5`).
- [ ] (g) [taste, straps from above] The straps read as low-poly faceted bands (`generated/sv/armor-5-pack/strap/*/post_top`).
