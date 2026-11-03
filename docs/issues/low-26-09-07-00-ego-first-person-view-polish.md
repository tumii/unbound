# Polish ego first-person beam, ports and arms

Area: render-3d
Where: ego rail beam start; port rigs, ski dish; first-person arms

Ego/first-person view items. Done when each item below is fixed or decided.

- [ ] (a) [ego rail beam start] The ego's own beam starts 0.3 m from the first-person camera and fills the right-centre quadrant as a cone for 1.5 s. Start the ego's beam a metre or two out, or clip it near the camera.
- [ ] (b) [port rigs, ski dish] Art, taste: the ego leaves the frame when looking up in every port, and at +20 degrees only a stray fragment (the back weapon) shows at the bottom edge; the heavy's body runs under the HUD corner panels in the shoulder ports; the dish rim is visibly faceted at 3 m; a directional dish (2r wide) is a thin sliver from behind. Pre-existing: the ego's nameplate sits between the crosshair and the head in port 1; teal crescents at the hip, knee and shoulder joints with no ski; a haloless 2 px crosshair element can vanish on bright override colours; the viewer's side camera pulls in tight against a hill (spring arm).
- [ ] (c) [first-person arms] First person shows no hands for two-handed small and medium weapons (grips below the frame; a known limit); the large-carrier left arm is a shapeless blob in the lower left of first person.
- [ ] (d) [large weapon and chaingun in first person] The heavy's mortar on the large carrier fills about the upper-left third of the first-person view above the horizon, an occluder on the sight line; chaingun S/M fill the lower-right quarter. Seen in `tools/scene_viewer/scenes/human_hands_d_laser_busy.sh` (`first/lance/600`, `first/switch/*`). In the same shots the side-arm reload hand is out of the first-person frame (pistol magazine change wholly, shotgun break all but the fist's top edge), so the laser going off reads as a fault rather than a busy hand.
