# Large TA cliffs still read as stacked boxes

Area: maps (TA converter), render (map features)
Where: `maps/tools/ta_rocks.py` (`asset_cover`)

On `ta_drydock` the tops of the large cliffs (the crescent seen in the overview, `--camera-at 0,-150000,500000 --look-at 0,0,28000`) are stair-stepped, with separate small cubes beside them. Cliff 184 shows a column of stacked rounded cubes (`--camera-at -320000,-50000,90000 --look-at -370000,0,50000`). The bar-shaped rocks at the team-1 wall foot read as rounded bars rather than stone. Up close, the feature render gives rounded edges, noise and bedding. The silhouette, though, follows the greedy cover's boxes: a 1 m cell, 90 % of the cells covered, thin parts left uncovered.
Not yet measured: how much of the rounding the feature cell adds. That needs a shot of one cliff with plain-box rendering beside the feature render.
The stone is also almost the same pale grey as the buildings; only the outlines separate them.

Done when a large cliff's top reads as slanted continuous faces with no separate cubes in the overview and close shots.
