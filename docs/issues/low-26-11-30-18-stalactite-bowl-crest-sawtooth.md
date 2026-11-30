# ubd_stalactite: bowl crests diagonal to the grid show a stair-step outline

Severity: low. Area: maps.

The level-III bowls meet in sharp creases (the paraboloid of each Worley cell rising to the ridge between two seeds). Where a crease runs diagonally to the 1 m height grid, its crest renders as a fine stair-step outline instead of a clean line: scene viewer, world frame, `--camera-at -330000,150000,80000 --look-at -150000,280000,40000` (near ridge at left), and `--camera-at -200000,220000,45000 --look-at -260000,260000,30000` (top edge). The steps are sub-metre and read at mid to close range; whether they jolt a skier crossing a ridge is open (P-MAP-113 (d)).

Fix: in `maps/ubd_stalactite_source/gen_stalactite.py` `bowl_eval`, round the crease over a metre or two (a smooth maximum of the two cells' paraboloids instead of the nearest-seed switch), keeping the bowl guard; judge by the same shots showing a clean crest.
