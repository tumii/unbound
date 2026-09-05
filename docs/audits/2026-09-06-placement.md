# katabatic_t2
# PLACEMENT: katabatic_t2
source_frame: x east, y north, origin at the map centre, extent 1624 x 1512 m   (from PLAN-improve-maps-again "Current state")
orientation: same   -- evidence is direct, not photographic: the checked-in source IS generated from `maps/classic_import/t2mis/Katabatic.mis` (present in this worktree), and `crop_grid` puts the source origin exactly on the MissionArea centre (-144, 0), so source (x, y) = mission (x + 144, y). Cross-checked against the Tribes 2 in-game overhead (`tribes-fandom-T2KatabaticMap-overhead.png`, north up): that shot shows one base upper-left and one lower-right with two X-shaped mid-field towers between them, matching team 2 at (-434, +385), team 1 at (+467, -174) and the two `stowr4` towers at (-97, -70) and (+191, +305). No mirror, no transpose.
bases: team1 (+467.4, -173.6)  team2 (-434.3, +384.6)   -- confirmed (identical to the manifest's flag_stand objectives to 0.1 m; the mission's own flag z is 96.6 / 90.2 m, ~14 m above terrain because the flag stands on the bunker roof)

| id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
|---|---|---|---|---|---|---|---|---|---|---|
| b1  | building |  +491.5 |  -170.5 | ground |   89.95 |  22.0 |  18.0 |   8.0 | team 1 main bunker (sbunk2), 25 m NE of the flag; low wide dome in the reference shot, so LOWER and WIDER than the converter's 24x24x10 default. Dims guessed +-4 m | Katabatic.mis + tribes-fandom-T2KatabaticFlagBase.png |
| b2  | pad      |  +396.0 |  -242.2 | ground |  -30.37 |  22.0 |  22.0 |   1.5 | team 1 vehicle pad (svpad); a flat hexagonal plate, height is a skirt only. Dims guessed | Katabatic.mis + tribes-fandom-T2KatabaticFlagBase.png |
| b3  | building |  +323.5 |  -100.8 | ground |    0.00 |  16.0 |  14.0 |   7.0 | team 1 second dome (smisc3). Dims guessed | Katabatic.mis |
| b4  | tower    |  +301.0 |  -270.0 | ground |   68.75 |  12.0 |  12.0 |  22.0 | team 1 side tower (stowr6). Dims guessed | Katabatic.mis |
| b5  | tower    |   -96.5 |   -70.2 | ground |  132.54 |  12.0 |  12.0 |  26.0 | mid-field tower (stowr4), the left X-tower in the overhead; sits on a raised mesa (mission z is 14 m above terrain, so `ground_relative` still reads right). Dims guessed | Katabatic.mis |
| b6  | building |  -431.3 |  +360.4 | ground |  179.91 |  22.0 |  18.0 |   8.0 | team 2 main bunker (sbunk2). Dims guessed | Katabatic.mis |
| b7  | pad      |  -461.4 |  +539.0 | ground |  115.92 |  22.0 |  22.0 |   1.5 | team 2 vehicle pad (svpad). Dims guessed | Katabatic.mis |
| b8  | building |  -308.6 |  +355.8 | ground |   90.00 |  16.0 |  14.0 |   7.0 | team 2 second dome (smisc3). Dims guessed | Katabatic.mis |
| b9  | tower    |  -350.5 |  +585.0 | ground |   33.23 |  12.0 |  12.0 |  22.0 | team 2 side tower (stowr6). Dims guessed | Katabatic.mis |
| b10 | tower    |  +190.6 |  +304.8 | ground |  -44.69 |  12.0 |  12.0 |  26.0 | mid-field tower (stowr4), the right X-tower in the overhead. Dims guessed | Katabatic.mis |

Not rows (decoration, per the brief): 5 x `sspir*` ice spires and 12 x `srock*` rocks; the converter already drops them.

No bridge on this map (`Katabatic.mis` contains no `*brdg*` interior). PLAYTEST step 8's "Katabatic where the research lists one" -> there is none.

Yaw convention warning: the `.mis` rotation angle is NOT the same sign as a world CCW yaw. On `dangerous_crossing_t2` the bridge pieces carry `rotation "0 0 1 32.29"` while the run's own direction is atan2 = -32.3 deg. The yaw column above is the raw mission angle (what `build_manifest` already writes today); if a base block looks turned the wrong way in the viewer, negate it for the whole map rather than per object.

# riverdance_t2
# PLACEMENT: riverdance_t2
source_frame: x east, y north, origin at the map centre, extent 840 x 1416 m   (from PLAN-improve-maps-again "Current state")
orientation: same   -- direct evidence, not photographic: the source is generated from `maps/classic_import/t2mis/RiverDance.mis` (present in this worktree); source (x, y) = mission (x + 336, y + 136) because `crop_grid` centres the crop on the MissionArea centre (-336, -136). No overhead screenshot of this map could be found anywhere reachable (the Fandom wiki has no Riverdance page; playt2.com's catalogue has no riverdance entry), so the mission file is the only reference and a mirror could not be ruled out photographically -- but it does not need to be, since the terrain and the objects come from the same file and cannot disagree.
bases: team1 (-76.0, -463.7)  team2 (+36.0, +530.0)   -- confirmed against the manifest. Team 1 sits 85 m HIGHER than team 2 (flag z 201.5 vs 116.2 m); a TribalOutpost note on the map says one side is the "inferno (low)" side and the other has "a nice crescent hill", so the height asymmetry is the original's, not a conversion error.

| id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
|---|---|---|---|---|---|---|---|---|---|---|
| b1  | building |   -76.0 |  -487.7 | ground |    0.00 |  30.0 |  24.0 |  14.0 | team 1 main base (bbase6), 24 m south of the flag. Dims guessed | RiverDance.mis |
| b2  | building |   -29.2 |  -356.1 | ground |    0.00 |  14.0 |  14.0 |   8.0 | team 1 outbuilding (bmisc2). Dims guessed | RiverDance.mis |
| b3  | building |   +84.0 |  -107.5 | ground |    0.00 |  14.0 |  14.0 |   8.0 | mid-field building (bmisc3). Dims guessed | RiverDance.mis |
| b4  | building |   +36.0 |  +554.0 | ground |  180.09 |  30.0 |  24.0 |  14.0 | team 2 main base (bbase6). Dims guessed | RiverDance.mis |
| b5  | building |   -30.1 |  +482.5 | ground |  -89.95 |  14.0 |  14.0 |   8.0 | team 2 outbuilding (bmisc2). Dims guessed | RiverDance.mis |
| b6  | building |   -32.9 |  +118.2 | ground |    0.00 |  14.0 |  14.0 |   8.0 | mid-field building (bmisc3). Dims guessed | RiverDance.mis |
| b7  | building |  +258.9 |   +44.7 | ground |   89.95 |  20.0 |  18.0 |  10.0 | east ridge bunker (bbunkd), sits at 277 m on the map's high shoulder. Dims guessed | RiverDance.mis |
| d1  | bridge_deck | +87.0,+55.0 -> +3.6,-40.0 | (endpoints) | 119.0 | (see note) | 110.0 | 12.0 | 1.5 | the mid-field river bridge: 8 alternating `bbrdgb`/`bbrdg1` pieces at 15.7 m spacing. IT IS A SLOPED SPAN in the original: the pieces' own z rises 109.6 -> 128.6 m over the 110 m run while the terrain under it drops to 53 m. A flat box cannot express that. Deck top 119 m is the midpoint compromise and leaves a ~10 m step at each end; the alternatives are two decks at 112 and 126 m (a 14 m step in the middle) or a `ramp`/wedge pair. Recommend one flat deck at 119 m and judging it in PLAYTEST step 8 | RiverDance.mis + own-source-elevation-northup.png |

Not rows: 5 x `brock8` rocks.

Yaw convention warning: see katabatic_t2's PLACEMENT.md -- the `.mis` angle sign does not match world CCW yaw on at least one map; verify once in the viewer and apply the same sign to all four T2 maps.

# dangerous_crossing_t2
# PLACEMENT: dangerous_crossing_t2
source_frame: x east, y north, origin at the map centre, extent 1016 x 1128 m   (from PLAN-improve-maps-again "Current state")
orientation: same   -- direct evidence: the source is generated from `maps/classic_import/t2mis/DangerousCrossing_nef.mis` (present in this worktree); source (x, y) = mission (x - 64, y + 160). The playt2.com screenshots of this exact mission (`playt2-classic-dangerouscrossing_nef-1.jpg`, `-3-bridge.jpg`) show the tapered obelisk base on a green hill with the narrow railed bridge deck running away downhill, which is what the manifest's own terrain and object list say; no mirror or transpose is possible, the terrain and the objects come from the same file.
bases: team1 (-277.9, +205.4)  team2 (+221.1, -125.1)   -- confirmed (the manifest's flag_stands agree to 0.1 m). Base-to-base 599 m.

| id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
|---|---|---|---|---|---|---|---|---|---|---|
| b1  | tower    |  -276.9 |  +207.2 | ground |   30.00 |  16.0 |  16.0 |  24.0 | team 1 base (dbunk_nefdcbunk): a TAPERED OBELISK about 16 m square and 24 m tall with the flag on a balcony near the top, NOT a 24x24x10 box. Dims from the playt2 shots, +-4 m | DangerousCrossing_nef.mis + playt2-classic-dangerouscrossing_nef-1.jpg |
| b2  | building |  -400.4 |   +15.4 | ground |    0.00 |  14.0 |  14.0 |   5.0 | team 1 flank building (dmisc1): the low dark saucer visible on the far ridge in the same shot. Dims guessed | DangerousCrossing_nef.mis |
| b3  | building |  -387.8 |  +290.4 | ground |   60.00 |  14.0 |  14.0 |   8.0 | team 1 rear building (dbunk_nefsmall). Dims guessed | DangerousCrossing_nef.mis |
| b4  | tower    |  +222.2 |  -123.4 | ground |   30.00 |  16.0 |  16.0 |  24.0 | team 2 base (dbunk_nefdcbunk), mirror of b1 | DangerousCrossing_nef.mis |
| b5  | building |  +320.8 |  -369.2 | ground |    0.00 |  14.0 |  14.0 |   5.0 | team 2 flank building (dmisc1). Dims guessed | DangerousCrossing_nef.mis |
| b6  | building |  +364.6 |   -87.4 | ground |  179.91 |  14.0 |  14.0 |   8.0 | team 2 rear building (dbunk_nefsmall). Dims guessed | DangerousCrossing_nef.mis |
| d1  | bridge_deck | -220.0,+156.5 -> -72.0,+63.0 | 77.5 | (from endpoints) | 175.0 | 10.0 | 1.5 | THE crossing, team 1 half: 6 `dbrdg3`/`dbrdg3a` pieces, all at mission z 75.9-76.0 while the terrain under them drops to 22.8 m -- so this really is a flat deck 53 m above a ravine floor, `ground_relative: false`. Endpoints extended half a segment past the outermost pieces. Deck top 77.5 = mission z + 1.5 (the +1.5 is a guess; terrain at the two ends is 66.0 and 70.3 m, so both ends stand 7-11 m proud of the ground -- one jetpack hop, acceptable per PLAYTEST 8). Width 10 m from the reference shot (a narrow railed walkway, NOT the 12 m BRIDGE_HALF_MM default) | DangerousCrossing_nef.mis + own-source-elevation-northup.png |
| d2  | bridge_deck | +21.0,+2.7 -> +168.9,-92.7 | 79.1 | (from endpoints) | 175.0 | 10.0 | 1.5 | THE crossing, team 2 half: 6 pieces at mission z 77.6, terrain under drops to 18.7 m. Same rules as d1 | DangerousCrossing_nef.mis |

The two decks are collinear (both bear -32.3 deg) with a 110 m gap between them at x -78..+28, where the terrain rises to 80-83 m -- i.e. the original's "long bridge" is two spans over two ravines with a natural saddle between them. Do NOT join them into one deck: the saddle would be buried.

Not rows: none (this mission has no rock/spire interiors).

Yaw convention warning: the bridge pieces carry `rotation "0 0 1 32.29"` but the run's own direction is atan2(dy, dx) = -32.3 deg. Take bridge/aqueduct yaw from the ENDPOINTS (the plan's own rule) and treat the building yaw column as the raw mission angle whose sign must be verified once in the viewer.

# raindance_t2
# PLACEMENT: raindance_t2
source_frame: x east, y north, origin at the map centre, extent 1240 x 1304 m   (from PLAN-improve-maps-again "Current state")
orientation: same   -- direct evidence: the source is generated from `maps/classic_import/t2mis/Raindance_nef.mis` (present in this worktree); source (x, y) = mission (x + 88, y + 128). The playt2.com shots of this exact mission (`playt2-classic-raindance_nef-2.jpg`, `-4.jpg`) show the raised base plaza with the tower block and green rolling hills behind, matching the manifest. Terrain and objects come from one file, so no mirror/transpose is possible.
bases: team1 (-194.8, +352.8)  team2 (+147.5, -426.5)   -- confirmed. Base-to-base 851 m. The Fandom wiki confirms the T:A remake's base composition, which is the same as this mission's: "a tower holding the flag stand and an underground section", "the Vehicle Pad is to the right of the main base when facing it", "in the midfield are two towers and a bridge spanning the river".

| id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
|---|---|---|---|---|---|---|---|---|---|---|
| b1  | building |  -151.9 |  +343.0 | ground |   89.95 |  36.0 |  30.0 |  16.0 | team 1 main base (dbase_nefRaindance): a raised plaza with a tall block on it; the plaza edge is what a capper skis over. Dims from playt2-classic-raindance_nef-2.jpg, +-6 m | Raindance_nef.mis |
| b2  | tower    |  -203.8 |  +368.6 | ground |   89.95 |  12.0 |  12.0 |  24.0 | team 1 flag tower (dtowr_classic1), 18 m from the flag -- the flag stand is ON this tower per the wiki | Raindance_nef.mis |
| b3  | building |  -182.8 |  +349.1 | ground |    0.00 |  10.0 |  10.0 |   6.0 | team 1 generator plug (dmisc_nefplug1). Dims guessed | Raindance_nef.mis |
| b4  | building |   -81.3 |  +381.7 | ground |  218.87 |  14.0 |  14.0 |   8.0 | team 1 outbuilding (dbunk_nefsmall). Dims guessed | Raindance_nef.mis |
| b5  | building |   -90.3 |  +183.7 | ground |    0.00 |  12.0 |  12.0 |   8.0 | mid-field object (dmisc_nefobj2). Dims guessed | Raindance_nef.mis |
| b6  | building |   -95.3 |   +70.5 | ground |    0.00 |  12.0 |  12.0 |   8.0 | mid-field object (dmisc_nefobj2). Dims guessed | Raindance_nef.mis |
| b7  | building |   +91.2 |  -375.9 | ground |  -89.95 |  36.0 |  30.0 |  16.0 | team 2 main base (dbase_nefRaindance) | Raindance_nef.mis |
| b8  | tower    |  +156.6 |  -442.2 | ground |  -90.14 |  12.0 |  12.0 |  24.0 | team 2 flag tower (dtowr_classic1) | Raindance_nef.mis |
| b9  | building |  +159.5 |  -446.7 | ground |    0.00 |  10.0 |  10.0 |   6.0 | team 2 generator plug (dmisc_nefplug1) | Raindance_nef.mis |
| b10 | building |   +10.6 |  -420.2 | ground |   30.37 |  14.0 |  14.0 |   8.0 | team 2 outbuilding (dbunk_nefsmall) | Raindance_nef.mis |
| b11 | building |   +48.6 |  -263.5 | ground |    0.00 |  12.0 |  12.0 |   8.0 | mid-field object (dmisc_nefobj2) | Raindance_nef.mis |
| b12 | building |   +40.3 |  -130.9 | ground |    0.00 |  12.0 |  12.0 |   8.0 | mid-field object (dmisc_nefobj2) | Raindance_nef.mis |
| b13 | building |   +99.0 |   +30.5 | ground |    0.00 |  12.0 |  12.0 |   8.0 | mid-field object (dmisc_nefobj1), stands on the map's high central shoulder (terrain 163 m). Dims guessed | Raindance_nef.mis |
| b14 | tower    |  +150.2 |  +378.7 | ground |    0.00 |  12.0 |  12.0 |  26.0 | mid-field tower (dmisc_neftower2) -- one of the wiki's "two towers in the midfield" | Raindance_nef.mis |
| b15 | tower    |  -237.1 |  -156.9 | ground |    0.00 |  12.0 |  12.0 |  26.0 | mid-field tower (dmisc_neftower1) | Raindance_nef.mis |

Bridge: SKIP, or rebuild it deliberately. The mission has exactly ONE bridge interior, `dmisc_nefrdbridge1` at (-73.9, +24.9), mission z 102.9. The terrain under that point is 70 m, and there is NO ravine anywhere near it (the 400 x 340 m neighbourhood is smooth rolling hills, 48-115 m). Encoded by the plan's rule this becomes a 60 x 12 m slab floating 33 m in mid-air over open ground -- a clear visual defect, and it would be the only floating object on any classic map. Options, in my order of preference: (a) drop it and note the omission in the README; (b) keep it but at `ground_relative: true` so it reads as a low mid-field platform; (c) keep the absolute z and add the tower/pillars it presumably stood on, which is out of this plan's scope. The wiki's "a bridge spanning the river" is a description of the T:A REMAKE, whose river this heightmap does not have.

Not rows: none.

Yaw convention warning: see dangerous_crossing_t2's PLACEMENT.md.

# raindance_t1
# PLACEMENT: raindance_t1
source_frame: x east, y north, origin at the map centre, extent 1240 x 1304 m   (from PLAN-improve-maps-again "Current state")
orientation: UNKNOWN -- no usable reference found for the Tribes 1 heightmap in this frame, and the checked-in terrain does not match its own mission. The manifest borrows `Raindance_nef.mis` (the Tribes 2 mission) for objects, but its heightmap comes from the Tribes 1 pack with `--flip-rows`. I correlated the two checked-in layer-0 PNGs (same 311x327 grid, same cell, same crop): the correlation is 0.015 -- statistically zero -- and stays near zero under every flip and 180 deg turn (0.024 / 0.017 / 0.034). These are not the same terrain, so nothing in the T2 overhead or the playt2 shots can be used to judge this map's orientation, and `--flip-rows` is unverifiable from here. Report this to the developer before any orientation key is chosen for this map; the safest reading is that the T1 pack heightmap for "Raindance" is either a different map or is decoded with the wrong row order/scale.
bases: team1 (-194.8, +352.8)  team2 (+147.5, -426.5)   -- these are the T2 twin's flags, copied verbatim; they are NOT independently confirmed for the T1 terrain. Terrain under them is 76.5 and 89.3 m (mission z 83.6 / 75.8), so the base blocks at least stand on ground.

| id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
|---|---|---|---|---|---|---|---|---|---|---|
| b1  | building |  -151.9 |  +343.0 | ground |   89.95 |  36.0 |  30.0 |  16.0 | team 1 main base (dbase_nefRaindance): a raised plaza with a tall block on it; the plaza edge is what a capper skis over. Dims from playt2-classic-raindance_nef-2.jpg, +-6 m | Raindance_nef.mis |
| b2  | tower    |  -203.8 |  +368.6 | ground |   89.95 |  12.0 |  12.0 |  24.0 | team 1 flag tower (dtowr_classic1), 18 m from the flag -- the flag stand is ON this tower per the wiki | Raindance_nef.mis |
| b3  | building |  -182.8 |  +349.1 | ground |    0.00 |  10.0 |  10.0 |   6.0 | team 1 generator plug (dmisc_nefplug1). Dims guessed | Raindance_nef.mis |
| b4  | building |   -81.3 |  +381.7 | ground |  218.87 |  14.0 |  14.0 |   8.0 | team 1 outbuilding (dbunk_nefsmall). Dims guessed | Raindance_nef.mis |
| b5  | building |   -90.3 |  +183.7 | ground |    0.00 |  12.0 |  12.0 |   8.0 | mid-field object (dmisc_nefobj2). Dims guessed | Raindance_nef.mis |
| b6  | building |   -95.3 |   +70.5 | ground |    0.00 |  12.0 |  12.0 |   8.0 | mid-field object (dmisc_nefobj2). Dims guessed | Raindance_nef.mis |
| b7  | building |   +91.2 |  -375.9 | ground |  -89.95 |  36.0 |  30.0 |  16.0 | team 2 main base (dbase_nefRaindance) | Raindance_nef.mis |
| b8  | tower    |  +156.6 |  -442.2 | ground |  -90.14 |  12.0 |  12.0 |  24.0 | team 2 flag tower (dtowr_classic1) | Raindance_nef.mis |
| b9  | building |  +159.5 |  -446.7 | ground |    0.00 |  10.0 |  10.0 |   6.0 | team 2 generator plug (dmisc_nefplug1) | Raindance_nef.mis |
| b10 | building |   +10.6 |  -420.2 | ground |   30.37 |  14.0 |  14.0 |   8.0 | team 2 outbuilding (dbunk_nefsmall) | Raindance_nef.mis |
| b11 | building |   +48.6 |  -263.5 | ground |    0.00 |  12.0 |  12.0 |   8.0 | mid-field object (dmisc_nefobj2) | Raindance_nef.mis |
| b12 | building |   +40.3 |  -130.9 | ground |    0.00 |  12.0 |  12.0 |   8.0 | mid-field object (dmisc_nefobj2) | Raindance_nef.mis |
| b13 | building |   +99.0 |   +30.5 | ground |    0.00 |  12.0 |  12.0 |   8.0 | mid-field object (dmisc_nefobj1), stands on the map's high central shoulder (terrain 163 m). Dims guessed | Raindance_nef.mis |
| b14 | tower    |  +150.2 |  +378.7 | ground |    0.00 |  12.0 |  12.0 |  26.0 | mid-field tower (dmisc_neftower2) -- one of the wiki's "two towers in the midfield" | Raindance_nef.mis |
| b15 | tower    |  -237.1 |  -156.9 | ground |    0.00 |  12.0 |  12.0 |  26.0 | mid-field tower (dmisc_neftower1) | Raindance_nef.mis |

Bridge: SKIP on this map too, for the same reason as `raindance_t2` plus one more: the only bridge interior would sit at absolute z 102.9 over T1 terrain of 99.8 m, i.e. a slab 3 m off the ground on a hillside with no ravine.

# dangerous_crossing_t1
# PLACEMENT: dangerous_crossing_t1
source_frame: x east, y north, origin at the map centre, extent 1016 x 1128 m   (from PLAN-improve-maps-again "Current state")
orientation: same (weak)   -- the manifest borrows `DangerousCrossing_nef.mis` (Tribes 2) for objects but takes its heightmap from the Tribes 1 pack with `--flip-rows`. Correlating the two checked-in layer-0 PNGs (identical 255x283 grid and crop): "same" scores 0.297, flipped rows 0.076, flipped columns 0.269, 180 deg 0.18. "Same" wins, so the `--flip-rows` choice is probably right, but 0.297 is far too low for the same terrain -- the T1 heightmap is a different (or badly scaled) surface. Treat the orientation as unconfirmed and report the mismatch.
bases: team1 (-277.9, +205.4)  team2 (+221.1, -125.1)   -- copied from the T2 twin, not independently confirmed. Terrain under them on the T1 grid is 106.8 and 87.8 m, so both base blocks stand on ground.

| id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
|---|---|---|---|---|---|---|---|---|---|---|
| b1  | tower    |  -276.9 |  +207.2 | ground |   30.00 |  16.0 |  16.0 |  24.0 | team 1 base (dbunk_nefdcbunk): a TAPERED OBELISK about 16 m square and 24 m tall with the flag on a balcony near the top, NOT a 24x24x10 box. Dims from the playt2 shots, +-4 m | DangerousCrossing_nef.mis + playt2-classic-dangerouscrossing_nef-1.jpg |
| b2  | building |  -400.4 |   +15.4 | ground |    0.00 |  14.0 |  14.0 |   5.0 | team 1 flank building (dmisc1): the low dark saucer visible on the far ridge in the same shot. Dims guessed | DangerousCrossing_nef.mis |
| b3  | building |  -387.8 |  +290.4 | ground |   60.00 |  14.0 |  14.0 |   8.0 | team 1 rear building (dbunk_nefsmall). Dims guessed | DangerousCrossing_nef.mis |
| b4  | tower    |  +222.2 |  -123.4 | ground |   30.00 |  16.0 |  16.0 |  24.0 | team 2 base (dbunk_nefdcbunk), mirror of b1 | DangerousCrossing_nef.mis |
| b5  | building |  +320.8 |  -369.2 | ground |    0.00 |  14.0 |  14.0 |   5.0 | team 2 flank building (dmisc1). Dims guessed | DangerousCrossing_nef.mis |
| b6  | building |  +364.6 |   -87.4 | ground |  179.91 |  14.0 |  14.0 |   8.0 | team 2 rear building (dbunk_nefsmall). Dims guessed | DangerousCrossing_nef.mis |

Bridges: DO NOT copy the T2 twin's two decks. They carry ABSOLUTE z (76.0 / 77.6 m) and the T1 terrain along their runs is completely different:
  - team 1 run (-214,+152) -> (-78,+67): T1 terrain is a flat 92.9, 94.1, 94.1, 95.1, 93.5, 93.1, 92.5, 88.2, 88.0, 79.5 m -- no ravine at all, and a deck at 77.5 m would be BURIED 15-19 m for its whole length.
  - team 2 run (+28,-2) -> (+162,-88): T1 terrain 66.4 ... 78.7 ... 65.6 m -- a deck at 79.1 m floats 1-16 m over a bump, not a crossing.
Options: (a) omit both bridges on this map and note it in the README (my recommendation: the T1 terrain has nothing to cross here, so a bridge is pure noise); (b) if a bridge is wanted for the map's name, site it from this map's own terrain -- the deepest usable line on the T1 grid should be found in the viewer first, not copied.

Not rows: none.

# katabatic_ta
# PLACEMENT: katabatic_ta
source_frame: x east, y north, origin at the map centre, extent 2108 x 2332 m   (from PLAN-improve-maps-again "Current state")
orientation: same   -- and unverifiable by any better means. Unlike the other four `_ta` maps this heightmap has NO symmetry at all (best east-west mirror 41.2 m, best north-south 42.7 m, both against a 45.5 m standard deviation, i.e. no better than chance), and it does not correlate with `katabatic_t2`'s terrain either (|r| <= 0.11 under every flip and quarter turn), so the T2 overhead cannot be registered against it. `flip_x: false`; nothing found argues for a flip.
bases: team1 (-72, -233)  team2 (+162, +29)   -- MOVED, with a caveat below. Today's stub flags at (-900, 0) / (+904, 0) sit ON the mountain rim that walls the map, not in the play area. The map is a large bowl (floor 60-90 m) ringed by a 200-275 m wall, and inside the bowl there are exactly TWO isolated flat-topped conical hills: the >198 m regions have centroids at (-72, -233) (summit 207.3 m, top ~70 m wide) and (+162, +29) (summit 216.8 m, top ~110 m wide), each standing 130 m above the bowl floor with a saddle down to 68 m between them. The Fandom wiki's T:A Katabatic text says flag routes go "around the outside of the hills which hold the bases and towers", so two isolated hills in the bowl is exactly the right shape. d = flag2 - flag1 = (+234, +262) -> |dy| >= |dx| by a hair, dy > 0, so `rotate_quarter_turns: 0` (the plan's Numbers table says 1; recompute).
  CAVEAT the developer must decide: base-to-base becomes 351 m, BELOW `classic_maps_test.cc`'s 400 m floor, and about a third of a normal Tribes CTF base separation. Either (a) the 4 m cell assumed for `KATA_height585_529.r16` is too small for this map (the file carries no scale; at 6 m the separation would be 527 m and the map 3.2 km wide), or (b) the test's lower bound moves for this map, or (c) the bases go somewhere else. I could find no third pair of base-like features to offer -- the rim is a wall and the bowl floor is featureless.

| id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
|---|---|---|---|---|---|---|---|---|---|---|
| b1 | building |  -72.0 | -233.0 | ground |  48.0 | 30.0 | 24.0 | 12.0 | team 1 main base on the south hill, flag on the roof. The T:A Blitz top-down shows one flat-roofed base block with a plaza and a separate tall pyramid tower joined by a walkway. Dims scaled off that shot, +-6 m | tribes-fandom-KatabaticBlitz-base-topdown.png |
| b2 | tower    |  -105.0 | -262.0 | ground |  48.0 | 14.0 | 14.0 | 28.0 | team 1 tower (the pyramid), on the away-from-enemy side of b1 as in the top-down. Hill top is ~70 m wide, so keep b1 and b2 inside a 60 m circle | tribes-fandom-KatabaticBlitz-base-topdown.png |
| b3 | pad      |  -25.0 | -205.0 | ground |  48.0 | 22.0 | 22.0 |  1.5 | team 1 vehicle pad, "next to the base" per the wiki; a circular pad is visible NE of the base in the Blitz shot. Sits on the hill shoulder | tribes-fandom Katabatic |
| b4 | building | +162.0 |  +29.0 | ground | -132.0 | 30.0 | 24.0 | 12.0 | team 2 main base on the north hill | as b1 |
| b5 | tower    | +195.0 |  +58.0 | ground | -132.0 | 14.0 | 14.0 | 28.0 | team 2 tower | as b2 |
| b6 | pad      | +115.0 |   +1.0 | ground | -132.0 | 22.0 | 22.0 |  1.5 | team 2 vehicle pad | as b3 |
| b7 | tower    | -650.0 | -520.0 | ground |   0.0 | 12.0 | 12.0 | 26.0 | secondary tower ("the secondary bases, although these are now simply towers"), on the flat 196 m rim shelf SW of team 1. Position a guess | tribes-fandom Katabatic |
| b8 | tower    | +530.0 | +480.0 | ground |   0.0 | 12.0 | 12.0 | 26.0 | secondary tower on the 183 m shelf NE of team 2, the rough counterpart of b7. Position a guess | tribes-fandom Katabatic |

No bridge and no aqueduct on this map.

Terrain defect worth reporting separately (pre-existing, from the `.r16`, not from this plan): 7.0 % of the grid -- a large contiguous block along the map's north edge plus its NE corner -- is one single exact height, 132.41 m. It renders as an enormous dead-flat green plane and it is inside the current stub spawn zone. With the bases moved to the bowl it falls ~1100 m behind team 2, so the new spawn boxes will not sit on it, but it will still be visible on the horizon from the north base.

# raindance_ta
# PLACEMENT: raindance_ta
source_frame: x east, y north, origin at the map centre, extent 2044 x 2044 m   (from PLAN-improve-maps-again "Current state")
orientation: same   -- no plan view of the T:A version is reachable. The terrain is strongly 180-degree rotationally symmetric about the map centre (RMS 2.57 m against a 12.50 m standard deviation; neither mirror axis is better than chance -- 14.6 m for both), so the two bases are a point-symmetric pair. `flip_x: false`.
bases: team1 (+176, -417)  team2 (-177, +415)   -- MOVED. Today's stub flags at (-872, 0) / (+876, 0) are point-symmetric but sit 872 m out on the map edge in undistinguished rolling ground. The two real base sites are the map's highest flat hilltops and the only symmetric pair of them: the >140 m regions have centroids at (-177, +415) and (+176, -417), summit 144.5 m, top about 45 m across, relief over 60 m 6.4-7.0 m, prominence over 300 m +32 m. Base-to-base 904 m (was 1748 m). d = flag2 - flag1 = (-353, +832) -> `rotate_quarter_turns: 0` (the plan's Numbers table says 1; recompute).

| id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
|---|---|---|---|---|---|---|---|---|---|---|
| b1 | building | +176.0 | -417.0 | ground | 113.0 | 36.0 | 30.0 | 16.0 | team 1 main base. The wiki's T:A description matches the T2 mission exactly ("a tower holding the flag stand and an underground section... the Vehicle Pad is to the right of the main base when facing it"), so I reuse the T2 twin's own base kit and its offsets, rotated onto this map's axis. Dims as `raindance_t2` b1 | tribes-fandom Raindance + screenshots/reference/raindance_t2/PLACEMENT.md |
| b2 | tower    | +206.0 | -440.0 | ground | 113.0 | 12.0 | 12.0 | 24.0 | team 1 flag tower, ~38 m behind b1 (the T2 twin's tower-to-base offset). The hilltop is only ~45 m across, so keep b1 and b2 within 40 m of the summit or one of them will hang off the slope | as b1 |
| b3 | pad      | +230.0 | -380.0 | ground | 113.0 | 22.0 | 22.0 |  1.5 | team 1 vehicle pad, to the right of the base when facing the enemy. Position a guess | tribes-fandom Raindance |
| b4 | building | -177.0 | +415.0 | ground | -67.0 | 36.0 | 30.0 | 16.0 | team 2, 180-degree partner of b1 | as b1 |
| b5 | tower    | -207.0 | +438.0 | ground | -67.0 | 12.0 | 12.0 | 24.0 | partner of b2 | as b2 |
| b6 | pad      | -231.0 | +378.0 | ground | -67.0 | 22.0 | 22.0 |  1.5 | partner of b3 | as b3 |
| b7 | tower    | +188.0 | -108.0 | ground |   0.0 | 12.0 | 12.0 | 26.0 | mid-field tower ("in the midfield are two towers and a bridge"); sits on a flat 132 m shoulder that the symmetry pairs with b8 | tribes-fandom Raindance + own-source-elevation-northup.png |
| b8 | tower    | -188.0 | +108.0 | ground |   0.0 | 12.0 | 12.0 | 26.0 | partner of b7 | as b7 |

Yaw column: 113 deg / -67 deg is "facing the enemy along the base axis" (atan2(+832, -353) = 113 deg); no reference fixes the base's own facing.

Bridge: NONE. The wiki's "a bridge spanning the river" belongs to a river this heightmap does not have -- the terrain between the bases is unbroken rolling ground, 85-122 m with no channel anywhere (measured along the whole base-to-base line and across the middle). A bridge row here would be a slab in the air, the same defect flagged on `raindance_t2`. Note the omission in the README instead.

Terrain warning for PLAYTEST step 5: this heightmap correlates with `raindance_t2`'s at 0.13 or less under every flip and turn, and visually it is uniform low-amplitude rolling hills with no landmark of any kind -- no mesas, no river, no base plateaus. Whatever the `.r16` is, it does not read as Raindance. Placing the bases on the two symmetric hilltops is the best that can be done from the data; it will not make the map recognisable.

# dangerous_crossing_ta
# PLACEMENT: dangerous_crossing_ta
source_frame: x east, y north, origin at the map centre, extent 2044 x 2044 m   (from PLAN-improve-maps-again "Current state")
orientation: same   -- there is nothing to mirror against: this map is a stub built from a bare `.r16` with no mission, and no top-down of the Tribes: Ascend version is reachable (the Fandom page carries one landscape screenshot only). But the source needs no orientation evidence, because the terrain answers the question itself: the checked-in heightmap is EXACTLY mirror-symmetric about x = 0 (RMS difference between the grid and its own east-west mirror is 0.00 m against a 38.05 m standard deviation; the best mirror axis found by an offset search is exactly x = 0). A CTF map with that symmetry has its two bases as mirror partners, so THE BASE AXIS IS EAST-WEST. Keep `flip_x: false`, `rotate_quarter_turns` follows from the bases below.
bases: team1 (-616, -305)  team2 (+616, -305)   -- MOVED. Today's stub flags at (0, -872) / (0, +876) are wrong twice over: they sit ON the map's own mirror plane (both flags on the symmetry line of a mirror-symmetric map, which no CTF map does) and they sit 872 m out on the north and south edges. The two real base sites are the map's two big mesas: the >215 m region on each side has its centroid at (-616, -305) and (+616, -305), summit 247.2 m, mesa top about 60 m wide at y = -305. Base-to-base becomes 1232 m (was 1748 m). d = flag2 - flag1 = (+1232, 0), so the k rule gives `rotate_quarter_turns: 1` (the plan's Numbers table says 0 for this map -- that value was derived from the stub flags and must be recomputed).

| id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
|---|---|---|---|---|---|---|---|---|---|---|
| b1 | tower    | -616.0 | -305.0 | ground |   0.0 | 16.0 | 16.0 | 24.0 | team 1 base: the wiki says T:A Dangerous Crossing is "two tower bases at either end of a long bridge"; use the same tapered obelisk as the T2 twin. Reconstruction | tribes-fandom Dangerous Crossing + own-source-elevation-northup.png |
| b2 | building | -560.0 | -215.0 | ground |   0.0 | 14.0 | 14.0 |  8.0 | team 1 rear building ("an Inventory Station on the hill behind the tower"); on the mesa shoulder. Reconstruction, position a guess | tribes-fandom Dangerous Crossing |
| b3 | pad      | -540.0 | -400.0 | ground |   0.0 | 22.0 | 22.0 |  1.5 | team 1 vehicle pad on the mesa's south shoulder. Reconstruction, position a guess | -- |
| b4 | tower    | +616.0 | -305.0 | ground | 180.0 | 16.0 | 16.0 | 24.0 | team 2 base, exact mirror of b1 | as b1 |
| b5 | building | +560.0 | -215.0 | ground | 180.0 | 14.0 | 14.0 |  8.0 | mirror of b2 | as b2 |
| b6 | pad      | +540.0 | -400.0 | ground | 180.0 | 22.0 | 22.0 |  1.5 | mirror of b3 | as b3 |
| d1 | bridge_deck | -270.0,-305.0 -> +270.0,-305.0 | 146.0 | (from endpoints) | 540.0 | 14.0 | 1.5 | THE crossing, on the base axis. Measured profile along y = -305: terrain is 143 m at both x = +-280, drops to 96.8 m at x = +-168 and rises to a 122 m knoll at x = 0. A flat deck with its top at 146 m therefore stands 3-5 m proud at both ends, clears the central knoll by 24 m and the canyon floor by 49 m. Reconstruction, but the terrain fits it well | own-source-elevation-northup.png |

Yaw column: 0 deg for team 1's cluster (facing east, towards the enemy) and 180 deg for team 2's; nothing in the reference fixes the facing.

Terrain note for the coder and for PLAYTEST step 5: the map's deepest feature is NOT the canyon the bridge crosses. Two very deep parallel ravines run north-south at x = +-140 (floor 8.8 m against 88 m rims, i.e. ~80 m deep) through the middle of the map; they read as the "deep valleys in front of each base" the wiki names as the escape route. Nothing is placed in them.

Everything above except the symmetry axis is a reconstruction. If the developer wants fewer invented objects, keep b1/b4 and d1 and drop the rest -- those three carry the map's identity.

# arx_novena_ta
# PLACEMENT: arx_novena_ta
source_frame: x east, y north, origin at the map centre, extent 2044 x 2044 m   (from PLAN-improve-maps-again "Current state")
orientation: same   -- no plan view of the original is reachable, but the terrain is exactly 180-degree rotationally symmetric about the map centre (RMS 0.03 m against a 22.90 m standard deviation; no mirror axis comes close -- best 23.6 m, i.e. no better than chance). That matches the wiki's "the bases are mirror images of each other" and means the two bases are a point-symmetric pair: base2 = -base1. `flip_x: false`.
bases: team1 (+90, -353)  team2 (-90, +353)   -- MOVED. Today's stub flags at (0, -872) / (0, +876) are point-symmetric (so the axis was right) but sit 872 m out among the edge hills. The real base sites are the two flat, prominent hilltops the symmetry pairs: the >106 m regions have centroids at (-90, +353) and (+90, -353), summit 109.1 m, 60 m wide, relief over 60 m only 3.7-4.5 m, prominence over 300 m +31 to +32 m; each stands 60 m above the river basin (46 m) directly below it. They are the only such pair in the map. Base-to-base 728 m (was 1748 m). d = flag2 - flag1 = (-180, +706), |dy| > |dx| and dy > 0 -> `rotate_quarter_turns: 0` (same as the plan's Numbers table, by luck).

| id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
|---|---|---|---|---|---|---|---|---|---|---|
| b1 | building | +90.0  | -353.0 | ground |  104.0 | 70.0 | 30.0 | 14.0 | team 1 villa: the Blitz top-down shows one long rectangular block with two internal courtyards and corner turrets, flag on the roof. This is the biggest single building on any classic map -- one block is the right simplification. Dims scaled off the top-down against a ~2 m suit; +-15 % | tribes-fandom-ArxNovenaBlitz-base-topdown.png |
| b2 | building | +90.0  | -318.0 | ground |  104.0 | 15.0 | 11.0 |  8.0 | team 1 rear annex (marker 3 in the top-down), on the villa's enemy-facing side | tribes-fandom-ArxNovenaBlitz-base-topdown.png |
| b3 | building | +155.0 | -365.0 | ground |  104.0 | 22.0 | 14.0 | 10.0 | team 1 outbuilding (marker 5), offset to the villa's flank | tribes-fandom-ArxNovenaBlitz-base-topdown.png |
| b4 | pad      | +60.0  | -420.0 | ground |  104.0 | 22.0 | 22.0 |  1.5 | team 1 vehicle pad: the wiki puts a base turret "behind near the Vehicle Pad", i.e. on the away-from-enemy side. Position a guess | tribes-fandom Arx Novena |
| b5 | building | -90.0  | +353.0 | ground |  -76.0 | 70.0 | 30.0 | 14.0 | team 2 villa, exact 180-degree partner of b1 | as b1 |
| b6 | building | -90.0  | +318.0 | ground |  -76.0 | 15.0 | 11.0 |  8.0 | partner of b2 | as b2 |
| b7 | building | -155.0 | +365.0 | ground |  -76.0 | 22.0 | 14.0 | 10.0 | partner of b3 | as b3 |
| b8 | pad      | -60.0  | +420.0 | ground |  -76.0 | 22.0 | 22.0 |  1.5 | partner of b4 | as b4 |
| d1 | bridge_deck | -200.0,0.0 -> +200.0,0.0 | 72.0 | (from endpoints) | 400.0 | 16.0 | 1.5 | the wiki's "bridge in the center of the map with pillars below it". Measured profile along y = 0: terrain is 74.4 m at both x = +-220 and 66.8 m at x = +-180, then flat at 42-46 m across the whole middle. A deck with its top at 72 m meets the ground within ~2 m at both ends and floats up to 30 m over the river basin -- exactly the "go behind the pillars under the bridge" geometry, minus the pillars (out of scope). This row is well supported by the terrain | tribes-fandom Arx Novena + own-source-elevation-northup.png |
| a1 | aqueduct | -100.0,+470.0 -> +300.0,+470.0 | 78.0 | (from endpoints) | 400.0 | 12.0 | -- | the wiki puts the radar "behind the main structure, between it and the aqueduct", and "all along the perimeter of the map are large aqueducts". y = +470 is directly behind team 2's villa. Measured terrain along that line: 73.8 at x = -100, dipping to 47.6 at x = +50, back to 78.6 at x = +200 and 70.6 at x = +300. A channel FLOOR at 78 m meets the ground within 4-7 m at both ends and floats up to 30 m over the dip -- the best-supported aqueduct line on the map. `width_m` is the channel width, so radius 6 m | tribes-fandom-ArxNovena-wide.png + own-source-elevation-northup.png |
| a2 | aqueduct | +100.0,-470.0 -> -300.0,-470.0 | 78.0 | (from endpoints) | 400.0 | 12.0 | -- | exact 180-degree partner of a1, behind team 1's villa | as a1 |

Yaw column: 104 deg for team 1's cluster and -76 deg for team 2's is simply "facing the enemy along the base axis" (atan2(+706, -180) = 104.3 deg); nothing in the reference fixes the villa's own facing, so overrule it freely.

Aqueduct caveat, for the plan's "the trough floats; follow-up": in the reference shot the aqueduct is a stone viaduct on a row of arches, ~15-20 m above the ground for its whole length. With the arches out of scope, a1/a2 will read as two 400 m ribbons hanging in the air over a dip. That is acceptable if the developer expects it; if not, the cheap fix is to lower each channel floor to about 5 m above the local ground and let it hug the terrain, which loses the ski line but never floats. Also note `arx_novena_ta.json` must contain EXACTLY ONE arc per the acceptance criteria -- a1 and a2 are two. Either the criterion loosens to "one aqueduct run per side" or only a1 is encoded; I would encode both and change the test, since one lone aqueduct on a point-symmetric map is visibly unfair.

Terrain notes: the river is unmistakable in the source -- a 25-40 m wide meander running roughly north-south through the centre at 40-50 m with tributary arms branching east at y = +30 and west at y = -100. The map's 12 corner and edge hills reach 150-160 m. The wiki's "buildings on the edges... streets... a temple per street" are not encoded: they are city dressing, not gameplay geometry, and the brief excludes decoration.

# drydock_ta
# PLACEMENT: drydock_ta
source_frame: x east, y north, origin at the map centre, extent 2044 x 2044 m   (from PLAN-improve-maps-again "Current state")
orientation: same   -- no top-down of the original exists in a form that can be registered against this heightmap (the Fandom wiki's "Dry Dock Overhead map" is `DryDocks.png`, a 1920x1080 in-engine landscape shot, not a plan view). Again the terrain settles it: the checked-in heightmap is near-exactly mirror-symmetric about y = 0 (RMS 5.11 m against a 36.76 m standard deviation; the best horizontal mirror axis found by offset search is exactly y = 0, and no vertical axis comes close -- best 28.02 m at x = +220). So THE BASE AXIS IS NORTH-SOUTH. Keep `flip_x: false`.
bases: team1 (-142, -455)  team2 (-142, +455)   -- MOVED. Today's stub flags at (-872, 0) / (+876, 0) lie on the map's own mirror line and, worse, on the white mountain wall along the west edge and the far-east plateau. The real base sites are the two flat shelves the symmetry pairs: a 60 m relief window finds them at (-136, -455) and (-149, +456) (relief over 60 m: 4.9 / 2.2 m, prominence over 300 m: +30 / +23 m, height 119-120 m). I round both to x = -142 so they are exact mirror partners. Base-to-base 910 m (was 1748 m). d = (0, +910) -> `rotate_quarter_turns: 0` (the plan's Numbers table says 1; recompute).

| id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
|---|---|---|---|---|---|---|---|---|---|---|
| b1 | pad      | -142.0 | -455.0 | ground |   0.0 | 60.0 | 44.0 |  3.0 | team 1 flag platform. The Blitz top-down shows the flag standing in the middle of a large flat concrete apron with yellow chevrons, buildings on its east edge -- a `pad`, not a building, is the right primitive for it. Dims from the top-down, +-10 m | tribes-fandom-DrydockBlitz-base-topdown.png |
| b2 | building | -108.0 | -455.0 | ground |   0.0 | 26.0 | 20.0 | 10.0 | team 1 main building on the east edge of the apron (markers 3/5 in the Blitz shot: two inventory stations). Dims a guess | tribes-fandom-DrydockBlitz-base-topdown.png |
| b3 | building | -196.0 | -418.0 | ground |  30.0 | 24.0 | 14.0 | 10.0 | team 1 uphill building with the radar on top (markers 2/4), NW of the flag apron. Position and dims a guess | tribes-fandom-DrydockBlitz-base-topdown.png + fandom text "uphill from the flag stand is a building..." |
| b4 | tower    | -176.0 | -500.0 | ground |   0.0 | 12.0 | 12.0 | 20.0 | team 1 tower near the flag stand ("a tower near the flag stand holds another station"). Reconstruction | tribes-fandom Drydock |
| b5 | building | +110.0 | -455.0 |    58 |   0.0 | 90.0 | 26.0 | 22.0 | team 1 capital ship in drydock: "each side of the map has a capital ship in drydock", and the terrain drops from the 120 m base shelf into a basin at 54 m exactly east of each base. z is ABSOLUTE (the hull sits in the dock, floor 54 m) -- a rare `ground_relative: false` building. Dims a guess; this is the map's landmark, so it is worth having even coarse | tribes-fandom-Drydock-wide.png + own-source-elevation-northup.png |
| b6 | pad      | -142.0 | +455.0 | ground | 180.0 | 60.0 | 44.0 |  3.0 | team 2, exact mirror of b1 | as b1 |
| b7 | building | -108.0 | +455.0 | ground | 180.0 | 26.0 | 20.0 | 10.0 | mirror of b2 | as b2 |
| b8 | building | -196.0 | +418.0 | ground | -30.0 | 24.0 | 14.0 | 10.0 | mirror of b3 | as b3 |
| b9 | tower    | -176.0 | +500.0 | ground | 180.0 | 12.0 | 12.0 | 20.0 | mirror of b4 | as b4 |
| b10| building | +110.0 | +455.0 |    58 | 180.0 | 90.0 | 26.0 | 22.0 | mirror of b5 | as b5 |

Terrain notes: the base shelf is flat at 119-121 m from x = -400 to x = -50 at both y = +-455, so b1..b4 all stand on level ground and the apron will not sit on a slope. The dock basin east of each base bottoms at 54 m. A third flat shelf at 119 m sits at the map centre (-72, 0); that is mid-field, not a base -- leave it empty. The west edge (x < -700) is a 200 m mountain wall; the far east (x > +700) is a second plateau. No bridge and no aqueduct on this map.

Everything except the symmetry axis and the shelf positions is a reconstruction.

