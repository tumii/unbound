# Fix impaler bolt, trail, viewmodel and blast visuals

Area: render-3d
Where: impaler projectile render; impaler trail (40 mm physics radius); impaler first-person draw; impaler ex-tip blast

Impaler rendering. Done when each item below is fixed.

- [ ] (a) [impaler projectile render] Bolts should stick in surfaces (visual), and a direct hit currently has no visual feedback beyond the target's health bar.
- [ ] (b) [impaler trail (40 mm physics radius)] The trail (40 mm physics radius) swallows the 15 mm bolt: a fat dark banded worm with a white tip; the ex-tip's red body plus dark trail is near-invisible against unlit ground. Thin the trail or lighten it.
- [ ] (c) [impaler first-person draw] In first person a "#" lattice sits across the lower centre with the trail threading through it. Fix the viewmodel.
- [ ] (d) [impaler ex-tip blast] The ex-tip's translucent red blast tints the blue victim purple during the blast; its drawn extent (~3.4 m at 300 ms) against the 6 m damage diameter is unphotographed. Check and align.
