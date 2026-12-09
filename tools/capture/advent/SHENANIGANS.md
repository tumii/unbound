# Advent videos 2 to 5: the "... and shenanigans" sections

Four clips of grapple and rubber tricks, each one capture from `replays/20261202-214646-ubd_drop-client-low.replay.ubd` of the main checkout (roster: imot = 0, tumi = 1, hendrik = 2).
`tools/capture/advent/shenanigans.sh` builds all four, or the one NN given as its argument, into `generated/advent/NN/shenanigans.mp4` (1920x1080, 60 fps). 02, 03 and 05 are one capture each without HUD; 04 is three captures joined by `clip_edit` (`04/shenanigans_edit.json`, hard cuts, audio kept).
Every NN's config directory `generated/advent/NN/config` is written by `advent_config` (`tools/capture/advent/config.sh`).
All times are recording ms of that replay.

## Scenes

| NN | scene | window | length |
|---|---|---|---|
| 02 | tumi swings imot round on a 13.8 m tether hooked to imot; the rope wraps the pillar at 499800; revolutions complete at 503200 and 505200 | 498600–506100 | 7.50 s |
| 03 | imot does donuts round the small orb at (-64.98, -178.54, 9.05) m, the rope lets go between 1577380 and 1577480 and imot is flung north at about 44 m/s | 1574000–1579400 | 5.40 s |
| 04 shot 1 | imot's highest rubber jump: onto the patch at (45.2, -165.2, 3.8) m at 82 m/s, lowest at 165660, climbing; 400 % after the bounce (`shenanigans.track.ubd`) | 164400–172000 | 3.50 s |
| 04 shot 2 | imot's first person with the ego HUD (`shenanigans_pov.track.ubd`): he throws a rubber grenade at 86760, its patch kicks him at 87380 at (35.5, 17.7, 6.8) m from (42.4, 21.7, −21.3) to (67.0, 33.9, 18.2) m/s, horizontal speed up to 75.1 m/s | 85960–88200 | 2.25 s |
| 04 shot 3 | a fixed ground eye on that catapult (`shenanigans_ground.track.ubd`) | 87000–89000 | 2.01 s |
| 05 | merry-go-round: tumi hooked to hendrik, hendrik to imot, imot to tumi, inside x [-117, -97] m, y [52, 75] m | 669540–675040 | 5.50 s |

04's shot 1 length: 164400–166400 at 100 % is 2000 ms, the 400 ms ramp to 400 % averages 250 % and gives 160 ms, 166800–172000 at 400 % gives 1300 ms: 3460 ms by the rule. Shots 2 and 3 run at 100 %. The renders measure 3.500000, 2.250000 and 2.016667 s (`ffprobe`), and the edit list's `out_ms` are these floored to 10 ms: 3500, 2250 and 2010. The section is 7.76 s (3500 + 2250 + 2010).

04's ground eye: E_xy = K + 40 m · n + 20 m · d, with K = (35500, 17700) mm the kick point, d = (0.892, 0.451) the unit horizontal direction after the kick and n = (−0.451, 0.892) its left normal: (35300, 62400) mm. The ground there, measured as the trace z of a medium spawned without z at E_xy (`scene_replay --map ubd_drop --until 200 --trace`), is 8292; the eye is 2500 mm above it, z 10792. If the still at 87380 shows imot hidden by terrain or a structure, E moves by 20 m along d, not up.

Expected length of `final/04.mp4` from the measured section lengths: logo 2000 + 3 × title 1500 + ad 4000 + feature 7933 + gameplay 6580 + shenanigans 7760 − 7 × fade 300 = 30673 ms, inside 28000–32000. Assembled with the earlier rule-based lengths it measured 30232 ms.

## Capture lines

Each opens a hidden window and needs a display. `R` is `replays/20261202-214646-ubd_drop-client-low.replay.ubd` of the main checkout, `C` is `generated/advent/NN/config`, `O` is `generated/advent/NN`, `H` is `tools/capture/advent/NN`, with NN the clip's own number.

```sh
./play --config-dir C --replay R --capture O/cap_shenanigans --capture-from 500600 --capture-to 506100 --capture-track H/shenanigans.track.ubd --capture-hud no
./play --config-dir C --replay R --capture O/cap_shenanigans --capture-from 1574000 --capture-to 1579400 --capture-track H/shenanigans.track.ubd --capture-hud no
./play --config-dir C --replay R --capture O/cap_shenanigans_1 --capture-from 164400 --capture-to 172000 --capture-track H/shenanigans.track.ubd --capture-hud no
./play --config-dir C --replay R --capture O/cap_shenanigans_2 --capture-from 85960 --capture-to 88200 --capture-track H/shenanigans_pov.track.ubd --capture-hud ego
./play --config-dir C --replay R --capture O/cap_shenanigans_3 --capture-from 87000 --capture-to 89000 --capture-track H/shenanigans_ground.track.ubd --capture-hud no
./play --config-dir C --replay R --capture O/cap_shenanigans --capture-from 669540 --capture-to 675040 --capture-track H/shenanigans.track.ubd --capture-hud no
```

## Stills

Frame numbers are 0-based frames of the finished mp4s, round(fraction × frame count) for the rendered counts 451 (02), 331 (05) and 325 (03). 04's frames are from the measured shot lengths (3500, 2250 and 2010 ms; shots 2 and 3 start at frames 210 and 345) and are not yet checked against a render. Run from the repo root.

```sh
still() { O=generated/advent/$1; mkdir -p "$O/stills"; ffmpeg -v error -y -i "$O/shenanigans.mp4" -vf "select=eq(n\,$2)" -frames:v 1 "$O/stills/shenanigans_$3.png"; }
still 02 78 00_pillar
still 02 45 01_swing
still 02 226 02_swing
still 02 406 03_swing
still 03 65 01_donut
still 03 162 02_donut
still 03 276 03_flung
still 04 69 01_bounce
still 04 77 02_bounce
still 04 86 03_bounce
still 04 258 05_throw
still 04 295 06_kick_pov
still 04 368 07_kick_ground
still 05 33 01_merry_go_round
still 05 166 02_merry_go_round
still 05 298 03_merry_go_round
```

The 04 bounce stills fall round the lowest sample at recording 165660. `05_throw` is shot 2 at 86760, `06_kick_pov` shot 2 at 87380, `07_kick_ground` shot 3 at 87380.

## Spares

Not captured, in case a scene is not the one remembered:
- 02: tumi on imot, 815400–893600 (2.42 turns over the episode).
- 03: imot on the orb at (-38.8, -144.9) m, 1451760–1462560 (7.85 turns, flung off at 43.5 m/s).
- 04: imot's second-highest rubber jump, patch at 146400, apex 449.4 m at 157500.
- 05: the other three-way windows, 698500–736780 and 885500–893580.

The mortar catapult is not in the replays: the nearest mortar blast to any agent with a large velocity kick is 155 m away, and every one of the ten largest kicks is on a rubber patch.
