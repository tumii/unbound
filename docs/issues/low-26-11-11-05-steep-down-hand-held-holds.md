# Steep-down hand-held holds: forearm on the crosshair, off hand lets go

Area: arms/animation
Where: `unbound/modelling/suit/hold_table.hpp` `k_hold_curves` (medium `k_small`/`k_medium` -60 and -89 keys, elbow hints; heavy `k_medium` grips); `tools/arm_layout/hold_search.hpp` (the view-cover metric does not weigh the screen centre)

Done when each item is fixed or accepted, judged by first-person pictures with the HUD crosshair drawn.

- [ ] (a) [medium, -80] The left forearm and its grey blade lie across the crosshair: with the chaingun M the white crosshair sits on the light-grey blade (`generated/sv/hold-barrel-aim/x_hud_medium_chaingun_m_p-80/1500.png`; on the previous rows it sat just above the blade, `main_medium_chaingun_m_p-80/1500.png`); with the disc launcher S the forearm covers it as well (also on the previous rows). The light and the heavy at -80 keep the centre clear.
- [ ] (b) [heavy impaler M, -45 and below] The off hand lets go of the gun and floats open-fingered in front of the chest (`fp_heavy_impaler_m_p-45/1500.png`, `side_heavy_impaler_m_p-60/1500.png`); at -30 it grips. The light at -80 shows the same release. A corrected picture keeps both hands on a two-handed gun down to -80 or moves the off hand clearly to a rest.
