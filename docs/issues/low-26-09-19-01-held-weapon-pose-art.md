# Fix held weapon and pose art defects

Area: render-3d
Where: chaingun M viewmodel; stowed chaingun at left shoulder; held mortar; scene viewer cameras; structure outline; nametag; folded impaler rests; carrier arms, impaler L; held poses; weapon presentation...

Held/posed weapon visuals across cameras. Done when each item below is fixed or decided.

- [ ] (a) [chaingun M viewmodel; stowed chaingun at left shoulder] The chaingun M viewmodel shows 3 barrels for a 5-barrel weapon; the stowed chaingun intersects the shell at the left shoulder; held weapons float about 1.5 m in front of the suit as untextured slabs (check against current renders).
- [ ] (b) [held mortar] From the side the held mortar is a thin bar about 90 % hidden by the torso.
- [ ] (c) [scene viewer cameras; structure outline; nametag] The back camera shows no weapon on the suit; the side camera's held weapon floats beside the suit; the purple structure outline breaks into dashes at range and along the half-pipe's bottom edge; the scene_viewer nametag is illegible over bright sky.
- [ ] (d) [folded impaler rests] Folded impaler rests are thin rods in the same tone as the carrier-arm segments, so a stowed gun and an arm look alike (colour-mode work). In 2D only a weapon part's forward/up face is drawn, so limb length never shows, open or folded (pre-existing).
- [ ] (e) [carrier arms, impaler L] Pre-existing: the medium's large carrier arm arches above the head through the nameplate; the impaler L's spine rear sits inside the heavy's helmet; the light's held pistol floats above both hands; the heavy's default held weapon floats above the right shoulder; an unexplained blue plate on the light's back (`close_melee_side/`); from the side the heavy's shoulder-carried large gun (mortar, grenade launcher L) is drawn over the back and top of the helmet, though the back view shows about 100 mm between them (depth order or perspective, unresolved).
- [ ] (f) [held poses] At +45 degrees the steadying forearm hides the visor from the front; mid-switch the pistol leaves the hand; the laser arm points at nothing until a beam exists; the melee trail fans many cyan lines over the upper body.
- [ ] (g) [weapon presentation at -78..+85 degrees] Pre-existing art: the gun sits inside the heavy's chest at -78 to -89 degrees (medium a sliver); the first-person viewmodel covers 40-60 % of the screen at +85; third person at +85 reads as hands on head with the barrel through the helmet; a sphere floats in front of the chest at some yaws.
