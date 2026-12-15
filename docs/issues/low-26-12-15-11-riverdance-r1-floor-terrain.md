# Riverdance: terrain still shows through the team-1 base floor

Area: maps (classic import)
Where: `maps/tools/t2_to_source.py` (`hole_carve`, `_convert`)

In the scene viewer (`t2_riverdance`, world frame, `--camera-at -86000,-486000,177000 --look-at -80000,-480000,172000`), the team-1 base floor shows a flat dark brown quadrilateral in the floor plane at the edge of the carved block (x -88000..-72000, y -504000..-488000, plus the square at -80000,-480000), and a large slanted brown terrain wedge at the lower right of that frame. Both sit next to terrain squares that are not carved: terrain sloping from an uncarved neighbour into a carved square still rises above the floor.

Done when the team-1 and team-2 base floors show no terrain face from inside the base.
