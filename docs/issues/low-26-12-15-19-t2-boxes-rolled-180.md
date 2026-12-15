# T2 boxes written rolled by 180 degrees

Area: maps (classic import)
Where: `maps/tools/t2_to_source.py` (interior placement)

`t2_dust_to_dust` converts, but two boxes come out with `yaw_deg 180, roll_deg 180` (an upside-down interior placement), which `test_local_z_is_vertical_but_for_the_riverdance_bridge` rejects. A roll of 180 about local x equals a yaw with z flipped, so such a box can be written upright.

Done when `t2_dust_to_dust` converts with every box upright and joins the T2 pack.
