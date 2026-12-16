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
| s2 | arx novena | vorpalkitty in first person through his 100.5 m/s peak, at half speed | `s2` |
| s3 | dangerous crossing | Busch's disc kills Katar from 37.5 m at about 32 m/s each; a short bullet cam; Busch dies about a second later | `s3` |
| s4 | arx novena | tumi's impaler S pair stops vorpalkitty's 30 m/s run | `s4` |
| s5 | arx novena | tumi's flag throw hangs 3.66 s, Busch catches it and captures 2.2 s later | `s5` |
| s6 | drop | Busch's mortar shell hits tumi in the air from 65.7 m; bullet cam and instant replay | `s6`, `s6_replay` |

s2 is kept: at 3673100 vorpalkitty is alive and moving, the speed bars full at 343 km/h.
No capture moved earlier for knowledge: the first-person stills at each fire (`s1_934220`,
`s3_pov1_805370`, `s4_4065380`, `s6_pov_662820`) show the victim.

## Captures

Expected and measured lengths are video ms at 60 fps (ffprobe).

| capture | replay | from | to | track | HUD | expected | measured |
|---|---|---|---|---|---|---|---|
| s1 | R_DROP1 | 932400 | 935800 | s1 | ego | 5711 | 5750 |
| s2 | R_ARX | 3670600 | 3674800 | s2 | ego | 4934 | 4950 |
| s3_pov1 | R_DC | 803600 | 805390 | s3 | ego | 2220 | 2233 |
| s3_ride | R_DC | 805390 | 805620 | s3 | killfeed | 767 | 783 |
| s3_pov2 | R_DC | 805620 | 806400 | s3 | ego | 1004 | 1033 |
| s4 | R_ARX | 4063600 | 4066800 | s4 | ego | 5207 | 5250 |
| s5_throw | R_ARX | 3605400 | 3608800 | s5 | killfeed | 4463 | 4483 |
| s5_catch | R_ARX | 3608800 | 3613300 | s5 | ego | 5623 | 5650 |
| s6_pov | R_DROP1 | 660600 | 662840 | s6 | ego | 2670 | 2683 |
| s6_tp | R_DROP1 | 662840 | 664700 | s6 | killfeed | 3083 | 3150 |
| s6_replay | R_DROP1 | 662840 | 663530 | s6_replay | killfeed | 1380 | 1383 |

`gameplay.mp4` (the cut of `gameplay_edit.json`): expected 36262, measured 36333 (range 33000-39500).

## Stills

In `generated/advent/17/stills/`, named by capture and recording ms:

- `s1_934220`: imot's view at the first fire, tumi in the centre, the round leaving;
- `s1_934630`: imot's view, both impaler trails converging on tumi;
- `s2_3673100`: vorpalkitty's view, the speed bars full at 343 km/h;
- `s3_pov1_805370`: Busch's view at the fire, Katar in the air above the crosshair;
- `s3_ride_805600`: the bullet cam, the disc below Katar in the middle third;
- `s4_4065380`: tumi's view at the first fire, vorpalkitty bracketed in the centre;
- `s4_4065670`: tumi's view, the impaler trail into vorpalkitty;
- `s5_throw_3606900`: behind tumi, the flag rising above him just after the throw;
- `s5_catch_3610520`: Busch's view, the flag hanging in front of him;
- `s5_catch_3612690`: Busch's view on the stand at the capture; the "captured" feed line follows a few frames later;
- `s6_pov_662820`: Busch's view at the fire, tumi bracketed ahead;
- `s6_tp_663500`: behind the shell, tumi in the middle third as it arrives;
- `s6_replay_663200`: the bullet cam, the shell mid-arc.
