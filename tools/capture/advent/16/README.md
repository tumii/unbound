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
| s2 | arx novena | imot's shuriken launcher kills Busch twice, 10 s apart; the gap at 400 % | `s2` |
| s3 | dangerous crossing | Katar carrying the flag midairs Busch, captures 1.6 s later, then midairs imot | `s3` |
| s4 | dangerous crossing | imot's climb on three rubber grenade bounces to about 658 m (orbit, 400 % between the bounces), then Peero's standing 368.4 m disc hit on him; bullet cam | `s4_climb`, `s4` |
| s5 | drop | imot at 33.5 m/s discs tumi from 82.2 m; bullet cam and instant replay | `s5`, `s5_replay` |

Knowledge shift: in Peero's first person at the fire (173400) imot shows no tag, so the `s4`
pov key and the `s4_pov` capture start moved 1000 ms earlier, from 171800 to 170800. After the
shift imot is still only a speck high above the crosshair, without a tag, at the fire. Every
other victim is visible in the shooter's first person at the fire.

## Captures

Expected and measured lengths are video ms at 60 fps (ffprobe).

| capture | replay | from | to | track | HUD | expected | measured |
|---|---|---|---|---|---|---|---|
| s1 | R_DROP1 | 490400 | 493900 | s1 | ego | 5577 | 5633 |
| s2 | R_ARX | 2773600 | 2787100 | s2 | ego | 9296 | 9350 |
| s3 | R_DC | 317200 | 325000 | s3 | ego | 10508 | 10583 |
| s4_climb | R_DC | 129700 | 171000 | s4_climb | killfeed | 14243 | 14283 |
| s4_pov | R_DC | 170800 | 173420 | s4 | ego | 3050 | 3067 |
| s4_tp | R_DC | 173420 | 177300 | s4 | killfeed | 6500 | 6567 |
| s5_pov | R_DROP1 | 351000 | 353290 | s5 | ego | 2720 | 2733 |
| s5_tp | R_DROP1 | 353290 | 355000 | s5 | killfeed | 2783 | 2850 |
| s5_replay | R_DROP1 | 353290 | 353940 | s5_replay | killfeed | 1300 | 1317 |

`gameplay.mp4` (the cut of `gameplay_edit.json`): expected 55377 (54377 plus the 1000 ms of the
knowledge shift), measured 55583. `assemble.py 16` makes the final 2000 + 55583 + 4000 - 600 =
60983 ms, measured 60983.

## Stills

In `generated/advent/16/stills/`, named by capture and recording ms:

- `s1_492600`: tumi's view at the disc's fire, Busch in the centre;
- `s1_492750`: tumi's view, the disc at Busch;
- `s2_2775660`: imot's view at the kill round's fire, Busch in the air;
- `s2_2775920`: imot's view, the round at Busch;
- `s2_2780000`: inside the 400 % stretch;
- `s2_2786080`: imot's view at the second kill round's fire, Busch in view;
- `s3_318920`: Katar's view at the fire, Busch in the air;
- `s3_318970`: Katar's view, the disc at Busch;
- `s3_320610`: Katar's view at the capture, the flag at the stand;
- `s3_324040`: Katar's view at the fire, imot in the air;
- `s3_324090`: Katar's view, the disc at imot;
- `s4_climb_131300`, `s4_climb_141950`, `s4_climb_158750`: imot on each bounce, the grenade's patch below him;
- `s4_climb_152000`: imot at the second apex above a summit; the valley floor is out of frame;
- `s4_pov_173400`: Peero's view at the fire, the disc leaving; imot a speck without a tag above;
- `s4_tp_174700`: the bullet cam, the disc mid-flight with imot ahead, sky only, no terrain in frame;
- `s4_tp_176100`: imot in the orbit's frame at the hit;
- `s5_pov_353270`: imot's view at the fire, tumi in the centre;
- `s5_tp_353930`: the disc ahead with tumi in the upper third, not the middle third;
- `s5_replay_353600`: the bullet cam, the disc mid-flight.
