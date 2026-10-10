# Tutorial map and parcours layout fixes

Area: maps/world
Where: maps/; maps/tutorial_source; maps/tutorial_source, stationFlatWeight; maps/tutorial_source, tunnel_wall; tutorial map spawn zones at start, step, bowl_exit

Fix the layout and readability faults of the tutorial map (`maps/tutorial_source/`); the map awaits a human map-maker pass before further agent work. Done when each item below is fixed or consciously accepted.

- [ ] (a) A simple guided map teaching movement (ski/jet/attach) and gunplay, wanted alongside the ship-v0 deliverable. Authoring only (PNG + manifest + structures); no scripting system: signage and geometry carry the teaching.
- [ ] (b) On the tutorial parcours the dash wall is collinear with the grind walls: 60 m along the tangent it forms one continuous ~250 m hairline from above with no readable gate. The five grind walls interpenetrate: 40 m long, 23 m apart along their axis, centrelines 1.21 m apart laterally, 2 m thick, giving ~17 m overlap at each junction and a 1.21 m sideways step every 23 m (expect doubled faces). Re-lay the walls so the gate reads and the grind walls neither overlap nor step. The map awaits a human pass before further agent work.
- [ ] (c) `stationFlatWeight` zeroes the rollers continuously from theta 51 to 112 degrees, so the dash-grind-pipe leg (~230 m) is a constant-slope ramp; the shoulders rise ~8 m over 40 m (about 11 degrees), so the corridor's edges do not read as edges from above. Adjust the flat weight or shoulders so the corridor edges read.
- [ ] (d) Theta 112 to 180 degrees (speed gate, beacon, home) has no built landmark. The `k_p_grind` and `k_p_pipe` respawns land on the previous obstacle's own top (7 m and 17.5 m up). Add a landmark and move the respawns to sensible ground positions.
- [ ] (e) From the start spawn a 13 px sky sliver shows on the west wall at the top of the 2.2 m entry slot. It is a sight line under `tunnel_wall` out of the base's open +-40 m side, not a mesh crack: the base is open at its sides now that the world extends past y = +-40 m. Close the base sides or accept it.
- [ ] (f) The 26.6 to 81 degree lip is physically intact (zero fillet) but reads as a soft brow under smooth normals; a structure box at the lip would give a real edge.
- [ ] (g) The tutorial map still has issues that a human map maker will fix; no further agent rounds on `maps/tutorial_source/` or the parcours until that pass is done. PLAYTEST §BG stays as the map maker's checklist.
- [ ] (h) Spawn-zone spans at start, step and bowl_exit are `[z-1000, z+1000]` with no surface inside, so spawns there fall back to the highest surface, about 2 m lower than the earlier explicit z. Tighten the spans or accept and document it.
