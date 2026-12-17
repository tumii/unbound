# Advent 16: playtest highlights II

`gameplay.sh` writes `generated/advent/16/gameplay.mp4` (five scenes on three maps). It needs a
display and the 12-15 server recordings in `replays/` of the main checkout:

- R_DROP1 `20261215-202700-ubd_drop-server-low.replay.ubd`
- R_ARX `20261215-204411-arx_novena_ta-server-low.replay.ubd`
- R_DC `20261215-220625-dangerous_crossing_t1-server-low.replay.ubd`

## Scenes

| scene | map | what | tracks |
|---|---|---|---|
| s1 | drop | tumi at 35.6 m/s chips Busch with two pistol rounds from 64 m, then discs him | `s1` |
| s2 | arx novena | tumi's impact impulse grenade knocks the flag out of diving Katar's hands (Katar lives, craters 1.9 s later); a fixed camera holds the flag, the crater and tumi's return 6.3 s after the burst | `s2` |
| s3 | dangerous crossing | Katar carrying the flag midairs Busch, captures 1.6 s later, then midairs imot | `s3` |
| s4 | dangerous crossing | imot's climb on three rubber grenade bounces to about 658 m (orbit, 400 % between the bounces), then Peero's standing 368.4 m disc hit on him; bullet cam | `s4_climb`, `s4` |
| s5 | drop | imot at 33.5 m/s discs tumi from 82.2 m; bullet cam and instant replay | `s5`, `s5_replay` |

Changes against the planned keys and windows, each for what the first cut showed:

- `s4` opens over Peero's shoulder instead of his first person: a `pose` key at 171800 with
  the eye 3 m behind, 0.8 m right of and 1.9 m above his standing position (-136.0, -190.2,
  121.1) m, pitched 36 degrees up towards imot at fov 120, and `s4_pov` is [171800, 173420]
  with the killfeed HUD. In his first person imot was an untagged speck in grey sky at the fire;
  the pose shows Peero's suit and the terrain low in the frame and imot tagged at the top. A
  `look_at` on imot was tried first: it centres imot about 77 degrees up and leaves Peero below
  the frame. The 1000 ms knowledge shift of the first cut is undone.
- The `s4` bullet cam rides ahead of the disc looking back down its path (`eye 1500,3000,1000
  at 0,-6000,0`): behind the steeply climbing disc the frame held only sky.
- The `s5` follow after the impact sits 2.5 m to the side (`eye 2500,-4000,1500`): straight
  behind imot, his flag pole split the frame and hid the blast.
- `s4_climb` looks steeply down on imot from 9 m above (`orbit ... radius 2500 height 9000`)
  on the climbs and falls between the bounces (keys at 142250 and 159050, back to the low
  orbit at 157350 for the third bounce), so the valley floor stays beneath him; the low orbit
  showed him alone in grey sky.
- `s5_pov` starts at 352270, the last 1000 ms before the fire: earlier, imot's own forearm
  covered a third of the frame.

Every victim is visible in the shooter's first person at the fire.

## Captures

Expected and measured lengths are video ms at 60 fps (ffprobe).

| capture | replay | from | to | track | HUD | expected | measured |
|---|---|---|---|---|---|---|---|
| s1 | R_DROP1 | 490400 | 493900 | s1 | ego | 5577 | 5633 |
| s2_pov1 | R_ARX | 1689870 | 1693380 | s2 | ego | 3632 | not yet measured |
| s2_ride | R_ARX | 1693380 | 1693770 | s2 | killfeed | 975 | not yet measured |
| s2_after | R_ARX | 1693770 | 1700400 | s2 | killfeed | 4799 | not yet measured |
| s3 | R_DC | 317200 | 325000 | s3 | ego | 10508 | 10583 |
| s4_climb | R_DC | 129700 | 171000 | s4_climb | killfeed | 14243 | 14283 |
| s4_pov | R_DC | 171800 | 173420 | s4 | killfeed | 2050 | 2067 |
| s4_tp | R_DC | 173420 | 177300 | s4 | killfeed | 6500 | 6567 |
| s5_pov | R_DROP1 | 352270 | 353290 | s5 | ego | 1450 | 1467 |
| s5_tp | R_DROP1 | 353290 | 355000 | s5 | killfeed | 2783 | 2850 |
| s5_replay | R_DROP1 | 353290 | 353940 | s5_replay | killfeed | 1300 | 1317 |

`gameplay.mp4` (the cut of `gameplay_edit.json`): expected 52217 (the captures' expected
lengths less `s2_pov1`'s 1000 ms warm-up and three 200 ms fades), measured not yet measured (range 49000-55500). `assemble.py 16` makes the final 2000 + gameplay + 4000 - 600 ms, not yet measured.

## Stills

In `generated/advent/16/stills/`, named by capture and recording ms:

- `s1_492600`: tumi's view at the disc's fire, Busch in the centre;
- `s1_492750`: tumi's view, the disc at Busch;
- `s2_pov1_1693370`: tumi's view at the grenade throw, Katar ahead and below with the flag;
- `s2_ride_1693700`: the bullet cam, the grenade close to Katar;
- `s2_after_1693900`: the fixed camera just after the burst, the flag loose near Katar;
- `s2_after_1695600`: Katar far up the frame just before the crater, the flag in the foreground;
- `s2_after_1697800`: inside the 300 % stretch, the flag lying, tumi walking;
- `s2_after_1700050`: tumi at the flag, the return line in the killfeed;
- `s3_318920`: Katar's view at the fire, Busch in the air;
- `s3_318970`: Katar's view, the disc at Busch;
- `s3_320610`: Katar's view at the capture, the flag at the stand;
- `s3_324040`: Katar's view at the fire, imot in the air;
- `s3_324090`: Katar's view, the disc at imot;
- `s4_climb_131300`, `s4_climb_141950`, `s4_climb_158750`: imot on each bounce, the grenade's patch below him;
- `s4_climb_152000`: imot at the second apex seen from above, the valley floor beneath him;
- `s4_climb_168000`: imot on the last climb seen from above, the valley floor beneath him;
- `s4_pov_173400`: over Peero's shoulder at the fire, his suit and the terrain low, the disc leaving, imot tagged at the top;
- `s4_tp_174700`: the bullet cam looking back down the disc's path, the disc over the terrain, Peero tagged below;
- `s4_tp_176100`: imot in the orbit's frame at the hit;
- `s5_pov_353270`: imot's view at the fire, tumi in the centre;
- `s5_tp_353930`: the disc ahead with tumi in the upper third, not the middle third;
- `s5_tp_354100`: beside imot after the impact, the blast past his shoulder and the flag pole at the left edge;
- `s5_replay_353600`: the bullet cam, the disc mid-flight.
