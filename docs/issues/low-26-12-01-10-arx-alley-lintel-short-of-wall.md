# Arx town alley lintel stops 1 m short of the east wall

Area: maps
Where: `maps/arx_novena_ta_source/arx_novena_ta.json` (lintel box TE (370.5, 9.5, 68.5) half (3.5, 0.5, 1.5), and its TW image); `src/unbound/world/arx_novena_ta_test.cc` `TownAlleyRampFillsTheAlleyFromWallToWall`

The jamb at the alley's ramp foot now stops at y 9, so the lintel over the alley entry (x 367..374, y 9..10, z 67..70) ends 1 m short of the east wall face at x 375. It is a notch, not a see-through slot (the jamb closes it from the south, the wall from the east); walking up the ramp and looking back south, the lintel visibly stops before the wall.

Done when the lintel reaches the wall (x 375) in both towns, or the notch is accepted after P-MAP-120.
