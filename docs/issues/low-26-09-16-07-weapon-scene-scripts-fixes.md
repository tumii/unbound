# Weapon scene scripts: re-aim, retime and add shots

Area: tools
Where: weapons_h_impaler_l_burst.sh; weapons_g_shuriken_l_flight.sh; tools/scene_viewer/scenes/weapons_j_chaingun_m_tracer_third.sh; weapons_i_*_side.sh; tools/scene_viewer color_a_rail_vs_mortar.sh

Fix the weapon scene scripts so they show their claims; done when each item below is photographed correctly.

- [ ] (a) `weapons_h_impaler_l_burst.sh` cannot show its own claim (side camera perpendicular to the spin axis, every sample on the symmetric pose); no picture shows more than one bolt in the air; the S (dual crossbow) silhouette was never photographed. Fix the camera and add the shots.
- [ ] (b) The flight scene `weapons_g_shuriken_l_flight.sh` fires the viewer's unaimed large-slot pose 15.7 degrees down, so the round hits the arena wall at 7.9 m after 40 ms and the 300/600 ms frames show only a hanging trail; the scene comment claims 28/69 m. Add `aim_at`/`look:` (any unaimed large-slot flight scene dies ~5-8 m out). Also no 2D-backend picture exists (the viewer is 3D-only).
- [ ] (c) Scene `weapons_j_chaingun_m_tracer_third.sh` shows no tracer (the suit hides it) and `weapons_i_..._side.sh` at 15 m cannot resolve the cone; re-aim both (side at 4 m, 1080p). The 16 m box holds one round at a time, so no picture shows a stream or the age taper.
- [ ] (d) The rail beam in flight has never been photographed: the `color_a_rail_vs_mortar.sh` scene fires at 300 ms but the art critic still saw no beam. Find out whether the arm-slot railgun fires on `fire` at all in the scene viewer and fix the scene so the beam can be captured.
