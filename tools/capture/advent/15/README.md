# Advent 15: playtest highlights I

Two sources for the reel of video 15: `gameplay.sh` writes `generated/advent/15/gameplay.mp4`
(six scenes on four maps), `shenanigans.sh` writes `generated/advent/15/shenanigans.mp4`
(imot and tumi's grapple sprint into a pillar). Both need a display and the 12-15 server
recordings in `replays/` of the main checkout:

- R_RABBIT `20261215-192925-ubd_rabbit_hole-server-low.replay.ubd`
- R_DROP2 `20261215-215501-ubd_drop-server-low.replay.ubd`
- R_ARX `20261215-204411-arx_novena_ta-server-low.replay.ubd`
- R_DC `20261215-220625-dangerous_crossing_t1-server-low.replay.ubd`

## Scenes

| scene | map | what | tracks |
|---|---|---|---|
| s1 | rabbit hole | imot's disc meets tumi head-on, 28.0 m | `s1` |
| s2 | drop | Katar discs vorpalkitty out of the air from 40.3 m | `s2` |
| s3 | arx novena | Busch hits Katar's 22.6 m/s flight from 50.8 m; bullet cam | `s3` |
| s4 | dangerous crossing | three cuts of tumi midairing vorpalkitty, then vorpalkitty's 47.0 m/s grab and capture | `s4_m1`-`s4_m3`, `s4` |
| s5 | arx novena | imot's shuriken kills tumi, tumi's impaler round kills imot 170 ms later; instant replay | `s5`, `s5_replay` |
| s6 | rabbit hole | tumi's 131.6 m midair disc on Busch; bullet cam and instant replay | `s6`, `s6_replay` |

The s5 replay orbit uses phase 90: of 0, 90, 180 and 270 it is the one whose frame at
2875900 shows tumi's impaler round beside imot. Every victim is visible in the shooter's
first person at the fire, so no capture moved earlier for knowledge.

## Captures

Expected and measured lengths are video ms at 60 fps (ffprobe).

| capture | replay | from | to | track | HUD | expected | measured |
|---|---|---|---|---|---|---|---|
| s1 | R_RABBIT | 3257600 | 3261200 | s1 | ego | 5304 | 5350 |
| s2 | R_DROP2 | 54400 | 57980 | s2 | ego | 5751 | 5800 |
| s3_pov | R_ARX | 2543600 | 2545510 | s3 | ego | 2197 | 2217 |
| s3_tp | R_ARX | 2545510 | 2546900 | s3 | killfeed | 2447 | 2483 |
| s4_m1 | R_DC | 149590 | 152300 | s4_m1 | ego | 2710 | 2717 |
| s4_m2 | R_DC | 199720 | 202500 | s4_m2 | ego | 2780 | 2783 |
| s4_m3 | R_DC | 282690 | 285400 | s4_m3 | ego | 2710 | 2717 |
| s4_grab | R_DC | 596900 | 599000 | s4 | killfeed | 2709 | 2733 |
| s4_pov | R_DC | 599000 | 610800 | s4 | ego | 4398 | 4417 |
| s4_cap | R_DC | 610800 | 612000 | s4 | killfeed | 1978 | 1983 |
| s5 | R_ARX | 2873500 | 2875980 | s5 | ego | 4700 | 4733 |
| s5_replay | R_ARX | 2875400 | 2875980 | s5_replay | killfeed | 2320 | 2333 |
| s6_pov | R_RABBIT | 2399000 | 2401390 | s6 | ego | 2820 | 2833 |
| s6_tp | R_RABBIT | 2401390 | 2403400 | s6 | killfeed | 2993 | 3067 |
| s6_replay | R_RABBIT | 2401390 | 2402210 | s6_replay | killfeed | 1640 | 1650 |
| shenanigans | R_DROP2 | 242800 | 266400 | shenanigans | no | 10354 | 10400 |

`gameplay.mp4` (the cut of `gameplay_edit.json`): expected 43397, measured 43483.

## Stills

In `generated/advent/15/stills/`, named by capture and recording ms:

- `s1_3260060`: imot's view, tumi ahead in the centre third with the disc arriving;
- `s2_56770`: Katar's view, vorpalkitty in the air, the disc's trail at him;
- `s3_tp_2545800`: the bullet cam, Katar in the middle third, the disc's trail beside him;
- `m1_151880`: tumi's view, the disc bursting at vorpalkitty;
- `m2_202070`: tumi's view, vorpalkitty in the air at the hit;
- `m3_284990`: tumi's view, vorpalkitty through the tunnel mouth at the kill;
- `s4_grab_598430`: vorpalkitty on the stand with the flag;
- `s5_2875960`: imot's view, tumi's impaler round streaking in;
- `s5_replay_2875900`: the orbit on imot, the impaler round beside him;
- `s6_tp_2402200`: behind tumi, Busch in the middle third as the disc arrives;
- `s6_replay_2401800`: the bullet cam, the disc mid-flight towards Busch;
- `shenanigans_255600`: behind imot during the sprint; tumi and the rope are out of frame;
- `shenanigans_264600`: the rope bent round the pillar.
