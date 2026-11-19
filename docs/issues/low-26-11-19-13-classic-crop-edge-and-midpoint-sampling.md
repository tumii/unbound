# Classic crops: clamped edges and midpoint sampling

Area: maps (classic import)
Where: `maps/tools/ter_to_source.py` (`crop_grid`), `maps/tools/t2_to_source.py` (`snap_area_to_terrain_squares`); map `t2_scarabrae`

- (a) `crop_grid` places sample `col` at `cx + (col - (cols-1)/2) * square`; when the crop count is even and the area sits on whole squares, every sample falls midway between two source vertices and Python's round-half-even pairs neighbours, halving the resolution. `t2_to_source` avoids it by snapping the area to the terrain squares first; route A (`ter_to_source.main`) and the TA route still call `crop_grid` unsnapped, so any re-conversion with an even count would silently halve those maps.
- (b) `t2_scarabrae`'s MissionArea starts at x -1215 m, west of the terrain's -1152 m origin, so about 127 m of the crop (14 columns) reads clamped edge heights: straight parallel ridges running to the baked south edge, and roughly the outer 100 m of team 1's spawn zone lies on them.
- (c) `t2_scarabrae`: the solid team-1 base box cuts up to 8.2 m into a hilltop at one corner (the original base floats clear; follows from the 9 m / -1152 m terrain origin), see also ISSUE 26-11-19-12.

Done when `crop_grid` itself never samples midway (or every caller snaps), and Scarabrae's spawn zone stays off clamped terrain (crop limited to the terrain, or the strip filled by tiling as the original engine repeats it).
