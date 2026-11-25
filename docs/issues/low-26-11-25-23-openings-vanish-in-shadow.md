# Openings in a wall in shadow do not read as holes

Area: render-3d
Where: src/unbound/render/shaders/structure.frag (structure face lighting)

A structure face in shadow gets the same flat tone as the floor, ceiling and side walls of an opening cut into it, so the mouth shows only as a break in the grid lines. In sun the same openings read clearly. Seen on `arx_novena_ta`: team 2's passage under the flag (`generated/sv/mapfixes-arx-1/t2_deck`, `t2_passage`), the corridor mouth on team 1's shaded side (`t1_corr_in_px` against `t1_corr_in_mx`), and team 2's pad disc (`t2_plaza_front`). A route then reads at a glance for one team and not the other. Done when the mouth of an opening cut into a shaded wall is darker than the wall or outlined, so it reads as a hole at engagement range.
