# Advent 17: playtest highlights III

`gameplay.sh` writes `generated/advent/17/gameplay.mp4` (five scenes on three maps) for the reel
of video 17, and `shenanigans.sh` writes `generated/advent/17/shenanigans.mp4`, its closing scene. It needs a display and the 12-15 server recordings in `replays/` of the main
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
| s6 | drop | Busch's mortar shell hits tumi in the air from 65.7 m; bullet cam and a fixed camera on the blast | `s6` |
## Deviations from the plan

- s6: the bullet cam leaves a mortar round that has ended for the overview, so from 663530 a fixed
  `pose` camera 30 m from tumi on the shell's incoming side, 10 m up, holds the blast until 663900
  (`follow` of Busch moved from 663530 to 663900). The pose is tumi's position at 663540 (68.6, 103.0, 9.0 m) seen from back
  along Busch's bearing.
- s3_pov2 ends at 807140, not 806400, so Busch's own death and its "k'ed out" feed line are on screen;
  from about 807160 Busch is out of the world and the view falls back to another player.

No capture moved earlier for knowledge: the first-person stills at each fire (`s1_934220`,
`s3_pov1_805370`, `s4_4065380`, `s6_pov_662820`) show the victim.

## Speed marks

While a capture's track runs slowed or sped up, the cut shows a speed mark at the top centre (x 800, y 24 of the 1920x1080 frame): two right-pointing triangles and the label `x` plus the speed percent / 100 without trailing zeros (25 % gives `x0.25`, 400 % gives `x4`), the same symbol for slow and fast stretches. A mark starts where the ramp away from 100 % starts and ends where the ramp back starts; a window under 300 ms is dropped, or absorbed by a window that starts where it ends. The windows are the `overlays` of `gameplay_edit.json` and `shenanigans_edit.json`; the scripts render the mark PNGs with `speed_mark.py` into `generated/advent/17/marks/`.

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
| s6_tp | R_DROP1 | 662840 | 664700 | s6 | killfeed | 3083 | 3150 |

`gameplay.mp4` (the cut of `gameplay_edit.json`): expected 33570 (range 32500-34700), measured: not yet captured.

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
- `s6_pov_662820`: Busch's view at the fire, tumi bracketed ahead;
- `s6_tp_663500`: behind the shell, tumi in the middle third as it arrives;
- `s6_tp_663620`: the fixed camera, the blast centred on tumi;
- `gameplay_mark_x0.3`, `gameplay_mark_x4`: frames 180 and 720 of `gameplay.mp4`, the speed mark at the top centre.

## Statistics

`stats.sh` writes `generated/advent/17/stats.mp4`, the statistics card between the gameplay and the
shenanigans (9 s, 1920x1080, 60 fps, a silent audio track; no display needed). It runs
`replay_info --facts` on the six server recordings of the 12-15 evening, all from `replays/` of the
main checkout, into `generated/advent/17/facts/`, and `playtest_stats.py` on those facts:

- `20261215-192925-ubd_rabbit_hole-server-low.replay.ubd`
- `20261215-202700-ubd_drop-server-low.replay.ubd`
- `20261215-204411-arx_novena_ta-server-low.replay.ubd`
- `20261215-215501-ubd_drop-server-low.replay.ubd`
- `20261215-220625-dangerous_crossing_t1-server-low.replay.ubd`
- `20261215-231945-dangerous_crossing_ta-server-low.replay.ubd`

Weapons are the share of kills by another agent, per weapon family (S/M/L sizes are one family;
a tie at third place lists every tied family); suits are the share of spawns, sampled every
100 ms. The longest midair counts kills, not hits; a pass is a thrown flag caught in the air by
another agent while it flew the whole way. The rows `playtest_stats.py` printed:

| key | body |
|---|---|
| top weapons | disc/chaingun/pistol/speed lance (48%/16%/7%/7%) |
| top suits | light/medium/heavy (49%/26%/26%) |
| chaingun rounds | 19,151 fired |
| longest midair | 131.9 m, tumi |
| fastest grab | 64.1 m/s (231 km/h, 143 mph), vorpalkitty |
| longest pass | 3.66 s, tumi -> Busch |

Below them "we can do better!" in the logo lettering. Rows 1-3 show from the start; rows 4-6 and
the brag line fade in one after another from 1500 ms, the brag line's glow running through the
faction colours back to green by 5100 ms. Stills: `stats_1000` (three rows), `stats_4000` (five
rows, the brag line mid-run), `stats_8983` (all six, the brag line green).

## Shenanigans

`shenanigans.sh` writes `generated/advent/17/shenanigans.mp4`, the "... and shenanigans" scene, from R_ARX: tumi (player 6, light) carries team 2's flag in from the south-west to Busch (player 7, heavy) standing on team 1's stand at (171.5, -311.0, 49.0) m, throws it at 3606870 and asks him to take it; Busch fires the boom blaster at tumi at 3607120 and thanks him; tumi flies south at about 47 m/s and craters at 3608990 at (164.6, -397.1, 46.5) m; Busch catches the flag in the air at 3610530 and captures at 3612690. Three captures joined by hard cuts in `shenanigans_edit.json`:

- `sh_tumi` (track `sh_tumi`): tumi's first person, 3603000 to 3606900; "take the flag from me" (CORE stand-in clip `take_flag.wav`) starts at video 1000 (rec 3604000, tumi about 70 m out);
- `sh_busch` (track `sh_busch`): Busch's first person at 40 % until 3607700; "thanks" (`thanks.wav`) starts at video 1000 (rec 3607300, 180 ms after the blast);
- `sh_replay` (track `sh_replay`): a fixed camera 47 m north of the stand and 30 m up, `eye 166773,-264108,78215 at 166773,-354108,48215 fov 60`, at half speed over the throw and the blast.

The match recorded no voice line in [3590000, 3614000], so the two lines come from the shipped CORE stand-in pack (tumi and Busch are team 1) and `shenanigans.sh` mixes them into the first-person clips with ffmpeg (`amix`, no normalisation) before the edit, since `edit.py` mixes no extra sounds.

The camera pose is the best of a search over 1920 poses round the midpoint of stand and crater (1776 with a clear eye, 34 meeting every requirement: stand and crater in frame and in line of sight, Busch in view at every 100 ms sample of 3606500-3613000, tumi and the flag in view in at least 95 % of them). The stand is 54.9 m and the crater 136.8 m from the eye; all targets lie within u [-0.15, 0.24], v [-0.70, 0.77] of the half-frame, so the speed mark at y 24-104 stays clear of them.

| capture | replay | from | to | track | HUD | expected | measured |
|---|---|---|---|---|---|---|---|
| sh_tumi | R_ARX | 3603000 | 3606900 | sh_tumi | ego | 3900 | not yet captured |
| sh_busch | R_ARX | 3606900 | 3608100 | sh_busch | ego | 2515 | not yet captured |
| sh_replay | R_ARX | 3606500 | 3613300 | sh_replay | killfeed | 7564 | not yet captured |

`out_ms` of each clip is the expected length floored to 10 ms less 20 ms (3880, 2490, 7540); where a measured capture differs from its expected length by more than 20 ms, `out_ms` is set to the measured length floored to 10 ms less 20 ms and a mark's `to_ms` is clipped to it. `shenanigans.mp4`: expected 13910 (range 13200-14600), measured: not yet captured. The capture line at video 6954 of the replay clip leaves 586 ms, the last 300 under the reel's fade to black.

Stills in `generated/advent/17/stills/`: `sh_tumi_3604000` (the take-flag line starts, the stand ahead), `sh_tumi_3606870` (the throw), `sh_busch_3607120` (the boom blaster fire, tumi ahead), `sh_busch_3607500` (tumi blown off), `sh_replay_3606870`, `sh_replay_3607120`, `sh_replay_3608990`, `sh_replay_3610530`, `sh_replay_3612690`, `sh_replay_3613240` (the capture line in the feed), `shenanigans_mark_x0.4` and `shenanigans_mark_x0.5` (the speed mark at the top centre).

## Reel

`series.json` video 17: the logo, the card "thanks for the playtest, guys!" (2500 ms), `gameplay.mp4`, `stats.mp4`, the title "... and shenanigans", `shenanigans.mp4`. Expected length 64680 ms (2000 + 2500 + 33570 + 9000 + 1500 + 13910 + 4000 - 6 x 300), measured: not yet assembled.
