# Guns on a switch path ignore the other guns' boxes

Severity: low
Area: animation

Tube guns on draw and stow paths do not avoid each other or the stowed guns (heavy, `--weapons sword,chaingun_s,impaler_m,pistol,mortar,railgun --arm-item weapon`, scene viewer, art critic):

- [ ] (a) Two guns stowing at once interpenetrate for about 20 ms in front of the chest just after the third switch (`--do switch:1@0,switch:2@1000,switch:4@1020,switch:3@1040`, side 1050, top 1040): the small gun's barrels pass through the medium gun. Accepted when the second stow path landed (it replaced a pop onto the stow); paths that avoid each other need new geometry.
- [ ] (b) An outgoing gun passes through the incoming gun on a plain switch (same scene, top 1020: the small gun through the medium gun's grip and stock).
- [ ] (c) A gun on its stow path passes through a stowed gun and its tubes at the waist (`--do switch:2@0,switch:3@1000,switch:5@1020,switch:4@1040`, side 1130).
- [ ] (d) A gun on its stow path passes through the large gun being drawn (same scene, side and back 1140).
- [ ] (e) Taste: stow paths end in a snap (about 0.3 m and a quarter turn in one 10 ms frame, back 1140-1150).
