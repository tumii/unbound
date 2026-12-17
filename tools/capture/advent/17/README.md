# Advent 17: playtest highlights III

`gameplay.sh` writes `generated/advent/17/gameplay.mp4` (six scenes on three maps) for the reel
of video 17. It needs a display and the 12-15 server recordings in `replays/` of the main
checkout:

- R_DROP1 `20261215-202700-ubd_drop-server-low.replay.ubd`
- R_ARX `20261215-204411-arx_novena_ta-server-low.replay.ubd`
- R_DC `20261215-220625-dangerous_crossing_t1-server-low.replay.ubd`

## Scenes

| scene | map | what | tracks |
|---|---|---|---|
| s1 | drop | imot at 35.3 m/s puts two impaler M rounds into tumi from about 40 m | `s1` |
| s2 | arx novena | imot grabs the flag in the air at 61.7 m/s, takes two hits and keeps it; the 30 s run home at 400 %, the capture at normal speed | `s2` |
| s3 | dangerous crossing | Busch's disc kills Katar from 37.5 m at about 32 m/s each; a short bullet cam; Busch dies about a second later | `s3` |
| s4 | arx novena | tumi's impaler S pair stops vorpalkitty's 30 m/s run | `s4` |
| s5 | arx novena | tumi's flag throw hangs 3.66 s, Busch catches it and captures 2.2 s later | `s5` |
| s6 | drop | Busch's mortar shell hits tumi in the air from 65.7 m; bullet cam and instant replay | `s6`, `s6_replay` |
## Deviations from the plan

- s5: the cut to Busch's first person is at 3607250, not 3608800 (s5_throw [3605400, 3607250],
  s5_catch from 3607250): from about 3607300 the camera behind tumi passes inside him.
- s5_catch ends at 3612830, not 3613300: after about 3612860 Busch's view passes through the
  flag stand's banner. The "captured" line is on screen from about 3612750.
- s6: the bullet cam leaves a mortar round that has ended for the overview, so from 663530 a fixed
  `pose` camera 30 m from tumi on the shell's incoming side, 10 m up, holds the blast until 663900
  (`follow` of Busch moved from 663530 to 663900); s6_replay ends on the same camera at 663900,
  not at 663530. The pose is tumi's position at 663540 (68.6, 103.0, 9.0 m) seen from back
  along Busch's bearing.
- s3_pov2 ends at 807140, not 806400, so Busch's own death and its "k'ed out" feed line are on screen;
  from about 807160 Busch is out of the world and the view falls back to another player.

No capture moved earlier for knowledge: the first-person stills at each fire (`s1_934220`,
`s3_pov1_805370`, `s4_4065380`, `s6_pov_662820`) show the victim.

## Speed marks

While a capture's track runs slowed or sped up, the cut shows a speed mark at the top centre (x 800, y 24 of the 1920x1080 frame): two right-pointing triangles and the label `x` plus the speed percent / 100 without trailing zeros (25 % gives `x0.25`, 400 % gives `x4`), the same symbol for slow and fast stretches. A mark starts where the ramp away from 100 % starts and ends where the ramp back starts; a window under 300 ms is dropped, or absorbed by a window that starts where it ends. The windows are the `overlays` of `gameplay_edit.json`; the scripts render the mark PNGs with `speed_mark.py` into `generated/advent/17/marks/`.

## Captures

Expected and measured lengths are video ms at 60 fps (ffprobe).

| capture | replay | from | to | track | HUD | expected | measured |
|---|---|---|---|---|---|---|---|
| s1 | R_DROP1 | 932400 | 935800 | s1 | ego | 5711 | 5750 |
| s2 | R_ARX | 3379140 | 3414000 | s2 | ego | 13921 | 13933 |
| s3_pov1 | R_DC | 803600 | 805390 | s3 | ego | 2220 | 2233 |
| s3_ride | R_DC | 805390 | 805620 | s3 | killfeed | 767 | 783 |
| s3_pov2 | R_DC | 805620 | 807140 | s3 | ego | 1736 | 1767 |
| s4 | R_ARX | 4063600 | 4066800 | s4 | ego | 5207 | 5250 |
| s5_throw | R_ARX | 3605400 | 3607250 | s5 | killfeed | 2675 | 2700 |
| s5_catch | R_ARX | 3607250 | 3612830 | s5 | ego | 6932 | 6983 |
| s6_pov | R_DROP1 | 660600 | 662840 | s6 | ego | 2670 | 2683 |
| s6_tp | R_DROP1 | 662840 | 664700 | s6 | killfeed | 3083 | 3150 |
| s6_replay | R_DROP1 | 662840 | 663900 | s6_replay | killfeed | 2120 | 2133 |

`gameplay.mp4` (the cut of `gameplay_edit.json`): expected 45242, measured 45333 (range 43000-47500).

## Stills

In `generated/advent/17/stills/`, named by capture and recording ms:

- `s1_934220`: imot's view at the first fire, tumi in the centre, the round leaving;
- `s1_934630`: imot's view, both impaler trails converging on tumi;
- `s2_3381640`: imot's view at the grab, high over the flag stand;
- `s2_3383350`: imot's view at the second hit, armor down, the flag still carried; no enemy is in view, the hit reads from the armor bar (1447/3500);
- `s2_3398000`: imot's view inside the 400 % stretch, the speed bars;
- `s2_3413340`: imot's view at the capture, the "imot captured" line in the feed;
- `s3_pov1_805370`: Busch's view at the fire, Katar in the air above the crosshair;
- `s3_ride_805600`: the bullet cam, the disc below Katar in the middle third;
- `s3_pov2_807100`: Busch's view as he goes down, the "Busch k'ed out" line in the feed;
- `s4_4065380`: tumi's view at the first fire, vorpalkitty bracketed in the centre;
- `s4_4065670`: tumi's view, the impaler trail into vorpalkitty;
- `s5_throw_3606900`: behind tumi, the flag rising above him just after the throw;
- `s5_catch_3607250`: Busch's view at the cut, the flag and sky above, tumi ahead;
- `s5_catch_3610520`: Busch's view, the flag hanging in front of him;
- `s5_catch_3612780`: Busch's view on the stand, the "Busch captured" feed line on screen;
- `s6_pov_662820`: Busch's view at the fire, tumi bracketed ahead;
- `s6_tp_663500`: behind the shell, tumi in the middle third as it arrives;
- `s6_tp_663620`: the fixed camera, the blast centred on tumi;
- `s6_replay_663200`: the bullet cam, the shell mid-arc;
- `s6_replay_663620`: the fixed camera, the blast centred on tumi;
- `gameplay_mark_x0.3`, `gameplay_mark_x4`: frames 180 and 720 of `gameplay.mp4`, the speed mark at the top centre.
