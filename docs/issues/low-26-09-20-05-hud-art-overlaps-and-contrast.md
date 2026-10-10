# Fix HUD overlaps and contrast over bright ground

Area: hud/ui
Where: render/hud.cpp; kill feed; kill feed, fps readout; nameplate clamp, centre message block; centre announce stack, shield bar, shock wash; shock blast wedge; own nameplate drawing in third person

One unit of work: fix HUD overlaps and contrast over bright ground. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **HUD art nits: viewmodel bars, scaling, pip gap, kill-feed**: Seen in the same screenshots: the impaler L burst is a tangle of slabs drifting up-left; the HUD does not scale with resolution; there is 1 px between the pistol pips and the next row's highlight on the six-row heavy panel; the kill-feed backdrop is offset from its text.
- [ ] (b) **Whole HUD loses contrast over bright ground**: Pre-existing: over the testbed's bright ground the whole HUD loses contrast (kill feed, fps). See also the ms/fps halo item.
- [ ] (c) **Remote nameplate clamps onto kill feed; centre message draws over suit in third person**: Pre-existing: a remote agent's nameplate clamps onto the kill feed when the agent is close or off-frame; the centre message block draws over the suit in third person.
- [ ] (d) **Centre announce through nameplate, white digits on shield bar, shock teal wash**: Pre-existing, seen in the night9 shots: the centre announce stack draws through the nameplate and its bar; white digits on the filled light-blue shield bar; the shock blast's full-screen teal wash for about 150 ms; `scene_viewer --arm-item protector` with a throw places nothing (use `--deployables`).
- [ ] (e) **Shock blast world geometry covers lower-left vitals at detonation**: Pre-existing: a large cyan wedge (the shock blast's world geometry) covers the lower-left vitals at detonation.
- [ ] (f) **Own nameplate draws over crosshair base and laser beam in third person**: In third person the own nameplate sits on the crosshair base and draws over the laser beam. Done when the own nameplate is moved or suppressed so it overlaps neither.
