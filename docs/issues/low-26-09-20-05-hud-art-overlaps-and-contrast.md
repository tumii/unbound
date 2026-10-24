# Fix HUD overlaps and contrast over bright ground

Area: hud/ui
Where: render/hud.cpp; kill feed, fps readout; shield bar, shock wash; shock blast wedge

One unit of work: fix HUD overlaps and contrast over bright ground. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **HUD art nits: viewmodel bars, pip gap**: Seen in the same screenshots: the impaler L burst is a tangle of slabs drifting up-left; there is 1 px between the pistol pips and the next row's highlight on the six-row heavy panel.
- [ ] (b) **Whole HUD loses contrast over bright ground**: Pre-existing: over the testbed's bright ground the whole HUD loses contrast (kill feed, fps). See also the ms/fps halo item.
- [ ] (d) **White digits on shield bar, shock teal wash**: Pre-existing, seen in the night9 shots: white digits on the filled light-blue shield bar; the shock blast's full-screen teal wash for about 150 ms; `scene_viewer --arm-item protector` with a throw places nothing (use `--deployables`).
- [ ] (e) **Shock blast world geometry covers lower-left vitals at detonation**: Pre-existing: a large cyan wedge (the shock blast's world geometry) covers the lower-left vitals at detonation.
