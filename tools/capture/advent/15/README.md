# Advent 15: playtest highlights I

Two sources for the reel of video 15: `gameplay.sh` writes `generated/advent/15/gameplay.mp4`
(six scenes on four maps), `shenanigans.sh` writes `generated/advent/15/shenanigans.mp4`
(imot and tumi's grapple sprint into a pillar, the camera circling inside their route). Both need a display and the 12-15 server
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
| s4 | dangerous crossing | three cuts of tumi midairing vorpalkitty, tumi's miss, then vorpalkitty's 47.0 m/s grab in first person and capture | `s4_m1`-`s4_m3`, `s4_tumi`, `s4` |
| s5 | arx novena | imot's shuriken kills tumi, tumi's impaler round kills imot 170 ms later; instant replay | `s5`, `s5_replay` |
| s6 | rabbit hole | tumi's 131.6 m midair disc on Busch; bullet cam, then a fixed camera beyond Busch | `s6` |

The s5 replay orbit uses phase 90: of 0, 90, 180 and 270 it is the one whose frame at
2875900 shows tumi's impaler round beside imot, and freezes at 2875960 so the impaler hit and both kill
lines show. Every victim is visible in the shooter's first person at the fire (`s4_tumi_597040` too), so no capture moved earlier for knowledge.

## Speed marks

While a capture's track runs slowed or sped up, the cut shows a speed mark at the top centre (x 800, y 24 of the 1920x1080 frame): two right-pointing triangles and the label `x` plus the speed percent / 100 without trailing zeros (25 % gives `x0.25`, 400 % gives `x4`), the same symbol for slow and fast stretches. A mark starts where the ramp away from 100 % starts and ends where the ramp back starts; a window under 300 ms is dropped, or absorbed by a window that starts where it ends. The windows are the `overlays` of `gameplay_edit.json` and `shenanigans_edit.json`; the scripts render the mark PNGs with `speed_mark.py` into `generated/advent/15/marks/`.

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
| s4_tumi | R_DC | 594880 | 597240 | s4_tumi | ego | 3007 | 3017 |
| s4_pov | R_DC | 596240 | 610800 | s4 | ego | 7767 | 7800 |
| s4_cap | R_DC | 610800 | 612000 | s4 | killfeed | 1978 | 1983 |
| s5 | R_ARX | 2873500 | 2875980 | s5 | ego | 4700 | 4733 |
| s5_replay | R_ARX | 2875400 | 2876400 | s5_replay | killfeed | 4000 | 4017 |
| s6_pov | R_RABBIT | 2399000 | 2401390 | s6 | ego | 2820 | 2833 |
| s6_tp | R_RABBIT | 2401390 | 2403000 | s6 | killfeed | 3433 | 3500 |
| shenanigans | R_DROP2 | 242800 | 266400 | shenanigans | no | 10354 | 10400 |

`shenanigans.mp4` (the cut of `shenanigans_edit.json`, the mux `shenanigans_raw.mp4` from 0 to out 10380, the measured 10400 less 20).

`gameplay.mp4` (the cut of `gameplay_edit.json`): expected 45544, measured 45633.

## Stills

In `generated/advent/15/stills/`, named by capture and recording ms:

- `s1_3260060`: imot's view, tumi ahead in the centre third with the disc arriving;
- `s2_56770`: Katar's view, vorpalkitty in the air, the disc's trail at him;
- `s3_tp_2545800`: the bullet cam, Katar in the middle third, the disc's trail beside him;
- `m1_151880`: tumi's view, the disc bursting at vorpalkitty;
- `m2_202070`: tumi's view, vorpalkitty in the air at the hit;
- `m3_284990`: tumi's view, vorpalkitty through the tunnel mouth at the kill;
- `s4_tumi_597040`: tumi's view, vorpalkitty in the air with the disc's trail beside him;
- `s4_pov_598430`: vorpalkitty's first person at the grab, no body in the centre;
- `s5_2875960`: imot's view, tumi's impaler round streaking in;
- `s5_replay_2875900`: the orbit on imot, the impaler round beside him;
- `s5_replay_2876200`: the frozen orbit after imot broke up, both kill lines in the killfeed;
- `s6_tp_2402200`: the fixed camera beyond Busch, Busch in the middle third, the disc's trail coming at him;
- `shenanigans_255600`: the circling camera during the sprint, imot, tumi and the rope in frame;
- `shenanigans_264600`: the rope bent round the pillar;
- `gameplay_mark_x0.3`, `gameplay_mark_x3`, `shenanigans_mark_x4`: frames 180, 1560 and 180 of the edited videos, the speed mark at the top centre.
