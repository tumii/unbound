# Tune thruster flame, plume and backfire look

Area: render-3d
Where: thruster plume drawing; k_thruster_backfire_max_radius_mm (3000), alpha 0.18; thruster flame drawing, backfire dome; heavy thruster cluster, idle cut-outs

Thruster flame rendering. Done when each item below is fixed or decided.

- [ ] (a) [thruster plume drawing] Thruster hemispheres/columns when jetting in third person are near-white, tens of metres, off-palette (art critic: blocker when judged on its own). Re-check against the current flame rendering.
- [ ] (b) [k_thruster_backfire_max_radius_mm (3000), alpha 0.18] The backfire sphere (`k_thruster_backfire_max_radius_mm` 3000, alpha 0.18) swallows the suit: faceted rim, washes out the faction colour.
- [ ] (c) [thruster flame drawing, backfire dome] (1) The dash flame is the same cone as the main flame, whitened and opaque, no longer wider. (2) The backfire dome is somewhat larger and doubled (one backfire per pod, 16 on the heavy). (3) Side-on, a forward shoulder flame at chin height in the aim line's cyan can read as a shot (third person only). Tune or decide.
- [ ] (e) [thruster plume drawing] Side-on while jetting straight up from standing (scene viewer, medium and heavy at 400 ms), the plumes read as straight vertical rods from the pack down through the ground, with jagged spikes at the heavy's feet; the shield domes are cut by the ground plane (art critic, pre-existing).
- [ ] (f) [thruster plume drawing] All pods share one exhaust direction, so a pod's plume runs through the suit's own parts: hovering, the upper pod's plume passes through the hip pod and down the leg; strafing, the far-side pods' plumes run through the torso (hidden by depth here, but at grazing angles a plume seems to come out of the body). A plume aimed straight away from the viewer shrinks to streaks from one point; check that it still reads as jetting at engagement distance (art critic, pre-existing).
- [ ] (d) [heavy thruster cluster, idle cut-outs] Taste items: the heavy's left case is a fan of about 8 crossing horizontal flames, one passing over the back of the neck; a lower main's sideways flame threads the neighbouring orbs; the heavy's main cluster reads as a bumper of balls; idle cut-outs have no glow although the CSV says 'slightly glowing when inactive' (a deviation to confirm or fix).
