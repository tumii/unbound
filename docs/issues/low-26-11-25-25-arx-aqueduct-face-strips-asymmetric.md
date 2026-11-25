# Arx Novena TA aqueduct outer-face strips differ between N and S

Area: maps
Where: maps/arx_novena_ta_source/arx_novena_ta.json (classic strips along the N and S aqueduct lines)

Thin classic strips along the aqueduct's outer faces were deleted on the N line (and E) as unsupported but kept on their S twins, through a terrain lookup whose frame was not verified; on the S face an extra outline line now ends mid-face next to house 3687 (`generated/sv/mapfixes-arx-4/house_moved_s`), and the remaining N strip (z 48 to 50 m, centre manifest (-193, 421.08)) runs through house 3107's body and the 0.16 m slot between it and the aqueduct. A classic covering at manifest (423.069, -145.592) also stands over a former puddle (solid to about 6 m). Done when the two faces match and no strip passes through a house.
