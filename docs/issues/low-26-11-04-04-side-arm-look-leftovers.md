# Side-arm look leftovers after the 23 cm side arms

Area: animation, render
Where: `unbound/modelling/weapon/weapon_geometry.hpp` (`detail::k_wrist_crossbow_limb_half_span`); `unbound/modelling/suit/hold_table.hpp` (light and heavy side-arm holds)

From the art review of the 23 cm side arms (shots: `generated/sv/sidearm-lengths/shots.sh`, `extra.sh`). Done when each item is fixed or accepted.

- [ ] (a) The wrist crossbow's open bar (half span 44 mm, the longest that passes `look_pitch_view_test`) reaches the screen centre with its left half-limb tip at the light suit's pitch -36 and -72 in first person; it clears the view-ray rule by about 2 px. The half span is capped by the light suit's side-arm hold: a hold that keeps the gun further under the view would let the limbs grow (the developer asked for 13 cm half-limbs).
- [ ] (b) The heavy looking down at -85 with a side arm sees only a sliver of the gun at the right frame edge (`fp_heavy_pistol_p-85`); the heavy side-arm rows at -85/-89 sit in `k_hold_cover_residuals` below the gun-share floor.
- [ ] (c) Pistol and shotgun now differ in silhouette (the pistol has a round barrel and a magazine) but share their colour; whether the folded wrist crossbow still looks like the stowed pistol is unjudged (no scene shot of the folded crossbow beside it).
- [ ] (d) The frontal view of the open crossbow bar is unphotographed (`open_front_medium` framed the torso; rerun with `--distance 2500`).
- [ ] (e) With the heavy's mortar slot current, a yellow side arm is drawn held level at the waist and stays level at view pitch -60 and +60 (scene viewer `--suit heavy --weapons buckler,shotgun,chaingun_s,disc_launcher_m,mortar --slot 4 --camera side`, `generated/sv/buckler-5a-pose/heavy/slot4/side/`, `heavy/pitch-60/`); art critic, unconfirmed whether this is the intended rest of the shotgun in that slot.
