# Fix wrist laser and turret beam glow, lag and nits

Area: render-3d
Where: laser beam glow in renderer (marker turret beam); `wristLaserBox`, `render::k_grapple_line_min_radius_mm`; wrist laser beam; wrist laser; turret render; protector marker

Wrist laser and marker-turret beam rendering. Done when each item below is fixed or decided.

- [ ] (a) [laser beam glow in renderer (marker turret beam)] The marker-turret beam's core washes out to white at the flash glow level (red at `--glow-percent 0`), so warm team colours and a colour override do not read in the core. Done when the core keeps its hue at full glow.
- [ ] (b) [`wristLaserBox`, `render::k_grapple_line_min_radius_mm`] Beam segment joints show small steps with glow (probably pre-existing). The pose-side `r/10` margin duplicates in spirit `render::k_grapple_line_min_radius_mm`. The vertical-forearm fallback of `wristLaserBox` is untested (unreachable when pointed). Done when the margin shares one constant and the fallback has a test or is removed.
- [ ] (c) [wrist laser beam] The beam's end is still the cast from the snapshot state, up to a tick of travel from the drawn aim.
- [ ] (d) [wrist laser] From behind the beam seems to leave the gun muzzle (the pointing forearm sits under the gun); the beam is a 1 px line that vanishes against the grid and at range (a width/glow option); the wrist box is the loudest object in first person at 1080p; box (effect colour) and beam (team colour) of another player can differ, and how beams obey a local colour override is open; always-on heavy beams add noise for a competitive config; the grey arm item stays in the pointing hand.
- [ ] (e) [turret render; protector marker] During acquisition the turret beam is drawn full length past the target and out through the bounds for about a second (looks like the old out-of-range defect); the emitter ball is 4-6 px at 8-12 m so facing is unreadable; a team-1 (red) player's turret is drawn dark navy, close to the blue enemy's colour; the outer turret shell is translucent (grid shows through); the overhead held marker covers the ego's name tag.
