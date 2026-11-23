# TA fitted buildings keep stepped faces on some sloped parts

Area: maps (classic import, TA)
Where: `maps/tools/mesh_fit.py` (`fit_world`), `maps/tools/ta_to_source.py` (routing)

After the shape fit, some sloped parts still read as 1 m stairs beside clean tapered pieces: Katabatic team 2's temple roof is clean on one ridge and stepped on the other, while team 1's temple is clean on both (`generated/sv/classic-ta-shape-fit/kat_t2_temple`, `kat_t1_temple`); a buttress or ramp behind the Raindance tower is a staircase on both twins (`rd_t1_far`, `rd_t2_twin`); Katabatic's platform corner posts mix clean boxes and stepped chevrons; a DX roof edge steps in 1 m increments. Unknown whether these groups went to the voxel path or the fit left pool cells.

Done when each named part is either one fitted primitive or documented as voxel by rule, checked per group in the converter's routing.
