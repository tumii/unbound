# Video 19: faux scoreboards (ftdm and rabbit)

`boards.sh` runs two scene_replay scenes with staged scoreboard rows, checks them, captures each with the Tab scoreboard held open by the camera track and writes one still each, all to `generated/advent/19/` (helpers in `scene_lib.sh`).
`BOARDS_CHECKS_ONLY=1 tools/capture/advent/19/boards.sh` runs the scenes and checks and stops before the captures.
The captures need a display.

Times follow `07/SCENES.md` "Time rule": `--do` times are scene ms; captures and track keys take recording ms = scene ms − 10.

## Scenes

| scene | map | mode | agents | staging |
|---|---|---|---|---|
| `b_ftdm` | `ubd_drop` | `ftdm` | team 1 (Ash light, Brick medium, Cinder heavy, Dune medium, Ember light) on y −22 m at x 135, 142, 150, 158, 165 m; team 2 (Fjord light, Gale medium, Haze heavy, Isle medium, Jade light) on y +22 m at the same x | team scores 1=18, 2=16; clock 240 s left; `--stats` k:d:dmg:taken:top for all ten |
| `b_rabbit` | `ubd_rabbit_hole` | `rabbit`, `--viewer 0` | Rabbit light at (−30, 8) m with the MERC flag; Fox medium at (−44, 16) m; Hound light at (−42, 12) m | clock 300 s left; `--stats` k:d:dmg:taken:top:banked for all three (banked 164, 92, 57) |

- **`b_ftdm`:** agent i (0..4) and agent i + 5 aim at each other (`aim_lead`) and hold fire for 4000 ms; every agent strafes 1500 ms one way, then 1500 ms the other (team 1 left first, team 2 right first), so both lines slide together toward −x and back with neighbours at least 6.8 m apart (x 123–165 m). `--until 4000`.
- **`b_rabbit`:** Rabbit looks along +x and holds forward for 4000 ms with 600 ms jets at 800 and 2400; Fox and Hound aim at Rabbit, hold fire and forward for 4000 ms. `--until 4000`.
- Fox stands at y 16000 mm: the first run passed its z check there (start z 10794 mm).

## Checks

Before any capture; a failure prints `boards: scene <name>: ...`.

| scene | check |
|---|---|
| `b_ftdm` | trace lines `score 0 1312`, `score 1 1064`, `score 2 948`, `score 3 673`, `score 4 419`, `score 5 1187`, `score 6 1051`, `score 7 819`, `score 8 662`, `score 9 538` |
| `b_rabbit` | trace lines `score 0 164`, `score 1 92`, `score 2 57` |
| `b_rabbit` | agents 0, 1, 2 start above z 8000 mm (first run: 22041, 10794, 14682) |

## Tracks

- `b_ftdm.track.ubd`: fixed eye at (137, −54, 42) m looking at (137, 0, 16.7) m, fov 70, high behind team 1 so team 2 shows just below the board; scoreboard on from 0.
- `b_rabbit.track.ubd`: follow agent 0, eye offset (6, 10, 10) m (right, forward, up), look offset (−2, −30, −8) m, looking back past the carrier at the chasers, fov 70; scoreboard on from 0.

## Captures

HUD set `video`, 1536x1080, config dir `generated/advent/19/config`.

| capture | recording ms | raw length |
|---|---|---|
| `b_ftdm.mp4` | 500–3500 | 3.017 s (ffprobe 3.016667) |
| `b_rabbit.mp4` | 200–2700 | 2.517 s (ffprobe 2.516667) |

## Stills

- `stills/b_ftdm_1500.png`: `b_ftdm.mp4` at 1.500 s.
- `stills/b_rabbit_1000.png`: `b_rabbit.mp4` at 1.000 s.
