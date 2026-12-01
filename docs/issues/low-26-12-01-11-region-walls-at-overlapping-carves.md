# Region walls missing where void z_span loops overlap

Area: render/maps
Where: `src/unbound/render/region_wall_mesh.hpp` (`buildRegionWallMesh`); `maps/arx_novena_ta_source/arx_novena_ta.json` (arc carve rectangles along the straight aqueduct runs); `maps/tools/ta_ride.py` (`bend_carves`, classic `ta_arx_novena`)

Where two void `z_span` loops overlap, the wall mesh misses the cut face, so sky or buried faces show through the hill beside the carve. The arx bends no longer overlap (one carve polygon per bend), but:
- the arc carve rectangles along arx_novena_ta's straight aqueduct runs overlap at their ends; probe `generated/probe/arxmore-4/walls_edit.txt` lists 76 visible miss samples, e.g. near world (299.5, -420.1), (284.3, -420.1) and (-15.3, -420.1);
- the classic `ta_arx_novena` still gets 8 overlapping sectors per bend from `ta_ride.py`'s `bend_carves`.

Done when the wall mesh closes the cut face over overlapping void loops (a render fix), or every source lays its carves out without overlaps, and no miss sample remains.
