# Advent 16: playtest highlights II

`gameplay.sh` writes `generated/advent/16/gameplay.mp4` (s1-s4 and s6, five scenes on four maps)
and `shenanigans.mp4` (s5, the closing "... and shenanigans" section). It needs a
display and the 12-15 server recordings in `replays/` of the main checkout:

- R_DROP1 `20261215-202700-ubd_drop-server-low.replay.ubd`
- R_ARX `20261215-204411-arx_novena_ta-server-low.replay.ubd`
- R_DC `20261215-220625-dangerous_crossing_t1-server-low.replay.ubd`
- R_RABBIT `20261215-192925-ubd_rabbit_hole-server-low.replay.ubd`

## Scenes

| scene | map | what | tracks |
|---|---|---|---|
| s1 | drop | tumi at 35.6 m/s chips Busch with two pistol rounds from 64 m, then discs him | `s1` |
| s2 | rabbit hole | Busch at about 26 m/s blasts standing imot into the air (fire 3138890), then midairs him at 34.8 m/s from 37.5 m (fire 3140030); Busch's first person | `s2` |
| s3 | arx novena | tumi's impact impulse grenade knocks the flag out of diving Katar's hands (Katar lives, craters 1.9 s later); a fixed camera holds the flag, the crater and tumi's return 6.3 s after the burst | `s3` |
| s4 | dangerous crossing | Katar carrying the flag midairs Busch, captures 1.6 s later, then midairs imot | `s4` |
| s5 (shenanigans) | dangerous crossing | imot's climb on three rubber grenade bounces to about 658 m (orbit, 400 % between the bounces), then Peero's two discs from his first person, the bullet cam, a camera that stops below the hit and turns onto imot | `s5_climb`, `s5` |
| s6 | drop | imot at 33.5 m/s discs tumi from 82.2 m, in his first person | `s6` |

In s2 the camera is Busch's first person (`pov @3136800 2`): imot stands ahead at the first
fire and is in the air at the second. This part of the recording lies after the match ended, so
the track opens with `close_summary @3136000`, which closes the post-match summary screen at that
recording time (it stays closed until the next summary arrives); without the key a capture draws
the summary over every frame.

Every slowed or sped stretch carries a speed mark at the top centre (the `overlays` of
`gameplay_edit.json` and `shenanigans_edit.json`; `gameplay.sh` renders the mark images with `speed_mark.py` into
`generated/advent/16/marks/`).

Changes against the planned keys and windows, each for what the first cut showed:

- `s5` stops its camera 24.5 m below the hit: the bullet cam's chase eye at 175850
  (-108818, -100784, 454221 mm) is held as a fixed `pose`, aimed at the disc every 10 ms
  (`linear 10` blends), so the camera swings once, in about 0.2 s of video, as the disc passes
  3.5 m from it, then a `look_at` holds imot after the hit.
- The `s5` bullet cam rides ahead of the disc looking back down its path (`eye 1500,3000,1000
  at 0,-6000,0`): behind the steeply climbing disc the frame held only sky.
- `s5_climb` looks steeply down on imot from 9 m above (`orbit ... radius 2500 height 9000`)
  on the climbs and falls between the bounces (keys at 142250 and 159050, back to the low
  orbit at 157350 for the third bounce), so the valley floor stays beneath him; the low orbit
  showed him alone in grey sky.

Every victim is visible in the shooter's first person at the fire, except that imot may read as
a speck at Peero's two shots (`s5_pov`).

## Captures

Expected and measured lengths are video ms at 60 fps (ffprobe). Every measured length is within
20 ms of the expected one, so no `out_ms` was adjusted.

| capture | replay | from | to | track | HUD | expected | measured |
|---|---|---|---|---|---|---|---|
| s1 | R_DROP1 | 490400 | 493900 | s1 | ego | 5619 | 5633 |
| s2 | R_RABBIT | 3136800 | 3141000 | s2 | ego | 6479 | 6483 (to be re-measured) |
| s3_pov1 | R_ARX | 1689870 | 1693380 | s3 | ego | 3640 | 3650 |
| s3_ride | R_ARX | 1693380 | 1693770 | s3 | killfeed | 975 | 983 |
| s3_after | R_ARX | 1693770 | 1700400 | s3 | killfeed | 4826 | 4833 |
| s4 | R_DC | 317200 | 325000 | s4 | ego | 10576 | 10583 |
| s5_climb | R_DC | 129700 | 171000 | s5_climb | killfeed | 14272 | 14283 |
| s5_pov | R_DC | 170500 | 173420 | s5 | ego | 3363 | 3367 |
| s5_tp | R_DC | 173420 | 176250 | s5 | killfeed | 4460 | 4467 |
| s6 | R_DROP1 | 351270 | 354600 | s6 | ego | 5558 | 5567 |

A new capture is right when its measured length is within 8 % of the expected one; where it
differs by more than 20 ms, the clip's `out_ms` in `gameplay_edit.json` is its measured length
floored to 10 less 20 and the marks are kept, their `to_ms` clipped to it (in `gameplay_edit.json`,
or `shenanigans_edit.json` for the s5 captures).

`gameplay.mp4` (the cut of `gameplay_edit.json`): expected 33750 ms (the clips' trimmed lengths,
34550, less four 200 ms fades), range 32700-34800, measured: to be measured by the capture run.
`shenanigans.mp4` (the cut of `shenanigans_edit.json`, joined by cuts): expected 21040 ms
(14260 + 2340 + 4440), range 20400-21700, measured: to be measured by the capture run.
`assemble.py 16` makes the final 2000 + 2500 + gameplay + 1500 + shenanigans + 4000 - 5 x 300 ms
(63290 ms from the expected cuts; measured value to be recorded after the run).

## Stills

In `generated/advent/16/stills/`, named by capture and recording ms:

- `s1_492600`: tumi's view at the disc's fire, Busch in the centre;
- `s1_492750`: tumi's view, the disc at Busch;
- `s2_3138890`: Busch's view at the first fire, imot standing ahead;
- `s2_3140030`: Busch's view at the midair fire, imot in the air ahead;
- `s2_3140250`: Busch's view, the disc at imot;
- `s3_pov1_1693370`: tumi's view at the grenade throw, Katar ahead and below with the flag;
- `s3_ride_1693600`: the bullet cam, the grenade close to Katar;
- `s3_after_1693900`: the fixed camera just after the burst, the flag loose near Katar;
- `s3_after_1695600`: Katar far up the frame just before the crater, the flag in the foreground;
- `s3_after_1697800`: inside the 300 % stretch, the flag lying, tumi walking;
- `s3_after_1700000`: tumi at the flag;
- `s3_after_1700100`: the return line in the killfeed;
- `s4_318920`: Katar's view at the fire, Busch in the air;
- `s4_318970`: Katar's view, the disc at Busch;
- `s4_320610`: Katar's view at the capture, the flag at the stand;
- `s4_324040`: Katar's view at the fire, imot in the air;
- `s4_324090`: Katar's view, the disc at imot;
- `s5_climb_131300`, `s5_climb_141950`, `s5_climb_158750`: imot on each bounce, the grenade's patch below him;
- `s5_climb_152000`: imot at the second apex seen from above, the valley floor beneath him;
- `s5_climb_168000`: imot on the last climb seen from above, the valley floor beneath him;
- `s5_pov_172280`: Peero's view at the first shot;
- `s5_pov_173400`: Peero's view at the second shot;
- `s5_tp_174700`: the bullet cam looking back down the disc's path, Peero tagged below;
- `s5_tp_175850`: the stopped camera below the hit;
- `s5_tp_175950`: the disc on its way up to imot;
- `s5_tp_176050`: the disc at imot seen from below;
- `s5_tp_176250`: imot falling after the hit, larger than at the hit;
- `s6_353270`: imot's view at the fire, tumi ahead;
- `s6_353940`: the disc at tumi in imot's view;
- `s6_354400`: the kill line;
- `gameplay_mark_x0.3`: frame 540 of `gameplay.mp4`, the speed mark at the top centre;
- `shenanigans_mark_x4`: frame 180 of `shenanigans.mp4`, the x4 mark at the top centre over imot's climb.
