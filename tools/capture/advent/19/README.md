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

# Video 19: capper scenes (walk, flights, VR4 grab clock)

`capper.sh` runs seven scene_replay scenes on `katabatic_ta` (ctf, 7v7 with roles) seen from the capper's first-person view, checks them, writes a step file per grab scene (six), captures seven clips and five stills, all to `generated/advent/19/`.
`CAPPER_CHECKS_ONLY=1 tools/capture/advent/19/capper.sh` runs the scenes and checks and stops before the captures.
The captures need a display. The HUD set `cap` is `ego.hud.cfg` plus the offense voice-timer box (`scene19_cap_hud`).
Times follow the same rule as above: `--do`, `--voice` and `--place` times are scene ms; captures and track keys take recording ms = scene ms − 10.

## Cast

Team 1 holds F1 (−312292, −539387); team 2 attacks it. Agent 1 is team 2's capper. Positions in mm.

| id | name | team | suit | role | position |
|---|---|---|---|---|---|
| 0 | Bastion (ego) | 1 | heavy | on_flag | (−317294, −536073) |
| 1 | Vex | 2 | light | capper | per scene |
| 2 | Warden | 1 | medium | defense | (−321723, −539136) |
| 3 | Sentry | 1 | medium | defense | (−308385, −547974) |
| 4 | Raid | 1 | medium | offense | (142741, 165384) |
| 5 | Breach | 1 | medium | offense | (159413, 154336) |
| 6 | Dart | 1 | light | capper | (128981, 126516) |
| 7 | Flint | 1 | light | capper | (120645, 132040) |
| 8 | Wisp | 2 | light | capper | (173173, 193204) |
| 9 | Maul | 2 | medium | offense | (−302700, −497757) |
| 10 | Cleave | 2 | medium | offense | (−277692, −514329) |
| 11 | Keep | 2 | medium | defense | (180314, 218463) |
| 12 | Bulwark | 2 | medium | defense | (193652, 209625) |
| 13 | Anvil | 2 | heavy | on_flag | (189223, 206562) |

The other 13 agents stand at their posts and take no actions.

## Scenes

Agent 1 faces yaw −123.53, pitch 0 in every scene.

| scene | agent 1 start | staging and actions | `--until` |
|---|---|---|---|
| `c_walk` | (−307873, −532718), ground | `--speed 1=30`, `1:move:f:3000@0` | 2000 |
| `c_fly150` | (−289276, −504654, 38000) | `--speed 1=150`, `1:look:-123.53,-8.19@0` | 2000 |
| `c_fly250` | (−273932, −481499, 38000) | `--speed 1=250`, `1:look:-123.53,-4.94@0` | 2000 |
| `c_vr4_call` | (−273932, −481499), ground | `--voice 1=VR4@500`, no other action | 3000 |
| `c_vr4_x3` | (−273932, −481499), ground | `--voice 1=VR4@0`, `--place 1=-273932,-481499,38000,-123.53,0,250@17970`, look at 17970 | 19700 |
| `c_vr4_x2` | as `c_vr4_x3` | the same with place and look at 15970 | 17700 |
| `c_vr4_x15` | as `c_vr4_x3` | the same with place and look at 13970 | 15700 |

The VR4 call is on tick 0, so the zero is tick 2000; the grab lands about 1, 3 and 5 s before it (speed class x3 times timing 300 %, 200 %, 150 %).

## Checks

Before any capture; a failure prints `capper: scene <name>: ...`.

| scene | check |
|---|---|
| all seven | agents 0, 2, 3 start above z 31000 mm |
| `c_walk` | agent 1 score step +300 in 680..880 ms |
| `c_fly150` | +600 in 890..1090 ms |
| `c_fly250` | +900 in 930..1130 ms |
| `c_vr4_call` | trace line `voice 1 VR4` at 200..1000 ms (inside the capture's window) |
| `c_vr4_x3` | trace line `voice 1 VR4`; +2700 in 18900..19100 ms |
| `c_vr4_x2` | +1800 in 16900..17100 ms |
| `c_vr4_x15` | +1350 in 14900..15100 ms |

Run of the checks (no fallback was needed):

```
capper: scene c_walk: agent 1 +300 at 780 ms
capper: scene c_fly150: agent 1 +600 at 990 ms
capper: scene c_fly250: agent 1 +900 at 1030 ms
capper: scene c_vr4_x3: agent 1 +2700 at 19000 ms
capper: scene c_vr4_x2: agent 1 +1800 at 17000 ms
capper: scene c_vr4_x15: agent 1 +1350 at 15000 ms
```

## Step files

`generated/advent/19/<scene>.step` holds one line `<ms> <delta>`: the scene's recording ms of agent 1's first score change and its size. A capture's grab time is the step ms minus the capture's from-ms.

## Captures

HUD set `cap`, 1536x1080, track `c_pov.track.ubd` (first-person view of agent 1), config dir `generated/advent/19/config`.

| capture | scene | recording ms | raw length |
|---|---|---|---|
| `c_walk.mp4` | `c_walk` | 0–1500 | 1.52 s |
| `c_fly150.mp4` | `c_fly150` | 0–1600 | 1.62 s |
| `c_fly250.mp4` | `c_fly250` | 0–1650 | 1.67 s |
| `c_vr4_call.mp4` | `c_vr4_call` | 0–3000 | 3.02 s |
| `c_vr4_x3.mp4` | `c_vr4_x3` | 17970–19620 | 1.67 s |
| `c_vr4_x2.mp4` | `c_vr4_x2` | 15970–17620 | 1.67 s |
| `c_vr4_x15.mp4` | `c_vr4_x15` | 13970–15620 | 1.67 s |

## Stills

`stills/c_walk_700.png`, `stills/c_fly150_900.png`, `stills/c_fly250_900.png`, `stills/c_vr4_x3_700.png` and `stills/c_vr4_call_1000.png`: the capture of that name at that video ms.
