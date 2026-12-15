# TA fitted buildings keep stepped faces on some sloped parts

Area: maps (classic import, TA)
Where: `maps/tools/mesh_fit.py` (`fit_world`), `maps/tools/ta_to_source.py` (routing)

After the shape fit, some sloped parts still read as 1 m stairs beside clean tapered pieces: Katabatic team 2's temple roof is clean on one ridge and stepped on the other, while team 1's temple is clean on both (`generated/sv/classic-ta-shape-fit/kat_t2_temple`, `kat_t1_temple`); a buttress or ramp behind the Raindance tower is a staircase on both twins (`rd_t1_far`, `rd_t2_twin`); Katabatic's platform corner posts mix clean boxes and stepped chevrons; a DX roof edge steps in 1 m increments. Unknown whether these groups went to the voxel path or the fit left pool cells.

Done when each named part is either one fitted primitive or documented as voxel by rule, checked per group in the converter's routing.

TA tile fits now score box candidates by their yawed cell raster, so straight diagonal walls become yawed boxes. What still steps on `ta_drydock` (scene viewer, world frame, `generated/sv/ta-diagonal-fit/shots.sh` and `extra.sh` in the session that judged it): the rounded and terraced corners of both base hulls (`b1_west`, `b1_front`, `b2_west`, `b2_top`), and on the leaning hull wall west of base 2 (`--camera-at -240358,461213,39000 --look-at -266000,440000,90000`) a cluster of small cubes at the crown and a sawtooth on its left edge. These land in the axis-region pool.
