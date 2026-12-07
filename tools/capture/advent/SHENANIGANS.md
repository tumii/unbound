# Advent videos 2 to 5: the "... and shenanigans" sections

Four clips of grapple and rubber tricks, each one capture from `replays/20261202-214646-ubd_drop-client-low.ubreplay` of the main checkout (roster: imot = 0, tumi = 1, hendrik = 2).
`tools/capture/advent/shenanigans.sh` builds all four, or the one NN given as its argument, into `generated/advent/NN/shenanigans.mp4` (1920x1080, 60 fps, no HUD).
All times are recording ms of that replay.

## Scenes

| NN | scene | window | length |
|---|---|---|---|
| 02 | tumi swings imot round on a 13.8 m tether hooked to imot; the rope wraps the pillar at 499800; revolutions complete at 503200 and 505200 | 498600–506100 | 7.50 s |
| 03 | imot does donuts round the small orb at (-64.98, -178.54, 9.05) m, the rope lets go between 1577380 and 1577480 and imot is flung north at about 44 m/s | 1574000–1579400 | 5.40 s |
| 04 | imot's highest rubber jump: onto the patch at (45.2, -165.2, 3.8) m at 82 m/s, lowest at 165660, still rising at about 480 m by 176360; 400 % after the bounce | 164400–176400 | 4.56 s |
| 05 | merry-go-round: tumi hooked to hendrik, hendrik to imot, imot to tumi, inside x [-117, -97] m, y [52, 75] m | 669540–675040 | 5.50 s |

04's length: 164400–166400 at 100 % is 2000 ms, the 400 ms ramp to 400 % averages 250 % and gives 160 ms, 166800–176400 at 400 % gives 2400 ms.

## Capture lines

Each opens a hidden window and needs a display. `R` is `replays/20261202-214646-ubd_drop-client-low.ubreplay` of the main checkout, `C` is `generated/advent/NN/config`, `O` is `generated/advent/NN`, `H` is `tools/capture/advent/NN`, with NN the clip's own number.

```sh
./play --config-dir C --replay R --capture O/cap_shenanigans --capture-from 500600 --capture-to 506100 --capture-track H/shenanigans.track --capture-hud no
./play --config-dir C --replay R --capture O/cap_shenanigans --capture-from 1574000 --capture-to 1579400 --capture-track H/shenanigans.track --capture-hud no
./play --config-dir C --replay R --capture O/cap_shenanigans --capture-from 164400 --capture-to 176400 --capture-track H/shenanigans.track --capture-hud no
./play --config-dir C --replay R --capture O/cap_shenanigans --capture-from 669540 --capture-to 675040 --capture-track H/shenanigans.track --capture-hud no
```

## Stills

Frame numbers are 0-based frames of the finished mp4s, round(fraction × frame count) for the rendered counts 451 (02), 331 (05), 325 (03) and 276 (04). Run from the repo root.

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
still 04 262 04_climb
still 05 33 01_merry_go_round
still 05 166 02_merry_go_round
still 05 298 03_merry_go_round
```

The 04 bounce stills fall round the lowest sample at recording 165660.

## Spares

Not captured, in case a scene is not the one remembered:
- 02: tumi on imot, 815400–893600 (2.42 turns over the episode).
- 03: imot on the orb at (-38.8, -144.9) m, 1451760–1462560 (7.85 turns, flung off at 43.5 m/s).
- 04: imot's second-highest rubber jump, patch at 146400, apex 449.4 m at 157500.
- 05: the other three-way windows, 698500–736780 and 885500–893580.

The mortar catapult is not in the replays: the nearest mortar blast to any agent with a large velocity kick is 155 m away, and every one of the ten largest kicks is on a rubber patch.
