# Side-arm look leftovers after the 23 cm side arms

Area: animation, render
Where: `unbound/modelling/weapon/weapon_geometry.hpp` (`detail::k_impaler_xs_limb_half_span`); `unbound/modelling/suit/hold_table.hpp` (light and heavy side-arm holds)

From the art review of the 23 cm side arms (shots: `generated/sv/sidearm-lengths/shots.sh`, `extra.sh`). Done when each item is fixed or accepted.

- [ ] (a) The impaler XS's open bar has a 66 mm half span (132 mm half-limbs) and is demoted from the held-gun view-ray check with the imploder XS; in first person it stays below the crosshair on every suit, closest on the medium at -36 (about 30 px). Open: from 5 m at gun height the thin flat bar reads as a line on a pistol; from above it is a clear cross. A bar with visible height, a forward sweep or a string would read as a crossbow from every side (art critic, stills `generated/sv/impaler-xs-arms/extra/*/held-5m/`).
- [ ] (b) The heavy looking down at -85 with a side arm sees only a sliver of the gun at the right frame edge (`fp_heavy_pistol_p-85`); the heavy side-arm rows at -85/-89 sit in `k_hold_cover_residuals` below the gun-share floor.
- [ ] (c) Pistol and shotgun now differ in silhouette (the pistol has a round barrel and a magazine) but share their colour; whether the folded impaler XS still looks like the stowed pistol is unjudged (no scene shot of the folded crossbow beside it).
- [ ] (d) The frontal view of the open crossbow bar is unphotographed (`open_front_medium` framed the torso; rerun with `--distance 2500`).
- [ ] (e) With the heavy's mortar slot current, a yellow side arm is drawn held level at the waist and stays level at view pitch -60 and +60 (scene viewer `--suit heavy --weapons buckler,shotgun,chaingun_s,disc_launcher_m,mortar --slot 4 --camera side`, `generated/sv/buckler-5a-pose/heavy/slot4/side/`, `heavy/pitch-60/`); art critic, unconfirmed whether this is the intended rest of the shotgun in that slot.
