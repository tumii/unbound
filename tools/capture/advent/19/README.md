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

# Video 19: capper scenes (walk, flights, VR8 spawn call and grab clock)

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
| `c_vr8_call` | (188640, 216545), ground, 8 m behind its own stand, `hold=6000` (inside a 6 s spawn hold, spawn shell drawn) | `--voice 1=VR8@3000`, no other action | 6500 |
| `c_vr8_x3` | (−273932, −481499), ground | `--voice 1=VR8@0`, `--place 1=-273932,-481499,38000,-123.53,0,250@37970`, look at 37970 | 39700 |
| `c_vr8_x2` | as `c_vr8_x3` | the same with place and look at 35970 | 37700 |
| `c_vr8_x15` | as `c_vr8_x3` | the same with place and look at 33970 | 35700 |

The spawn call is at 3000 ms so that the lesson's narration of the segment, from 400 ms, ends before it.
The VR8 call is on tick 0 of the grab scenes, so the zero is tick 4000; the grab lands about 1, 3 and 5 s before it (speed class x3 times timing 300 %, 200 %, 150 %).

## Checks

Before any capture; a failure prints `capper: scene <name>: ...`.

| scene | check |
|---|---|
| all seven | agents 0, 2, 3 start above z 31000 mm |
| `c_walk` | agent 1 score step +300 in 680..880 ms |
| `c_fly150` | +600 in 890..1090 ms |
| `c_fly250` | +900 in 930..1130 ms |
| `c_vr8_call` | trace line `voice 1 VR8` at 2800..3200 ms (inside the capture's window) |
| `c_vr8_x3` | trace line `voice 1 VR8`; +2700 in 38900..39100 ms |
| `c_vr8_x2` | +1800 in 36900..37100 ms |
| `c_vr8_x15` | +1350 in 34900..35100 ms |

Run of the checks (no fallback was needed):

```
capper: scene c_walk: agent 1 +300 at 780 ms
capper: scene c_fly150: agent 1 +600 at 990 ms
capper: scene c_fly250: agent 1 +900 at 1030 ms
capper: scene c_vr8_x3: agent 1 +2700 at 39000 ms
capper: scene c_vr8_x2: agent 1 +1800 at 37000 ms
capper: scene c_vr8_x15: agent 1 +1350 at 35000 ms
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
| `c_vr8_call.mp4` | `c_vr8_call` | 0–6000 | 6.02 s |
| `c_vr8_x3.mp4` | `c_vr8_x3` | 37970–39620 | 1.67 s |
| `c_vr8_x2.mp4` | `c_vr8_x2` | 35970–37620 | 1.67 s |
| `c_vr8_x15.mp4` | `c_vr8_x15` | 33970–35620 | 1.67 s |

The VR8 grab captures show the offense timer row "Vex  grab Ns" because replay playback rebuilds the chat, and with it the voice timers, from the one-shot messages of the 50 s before the position (`k_one_shot_window_ns`, longer than the longest voice timer's 45 s plus blink and fade), so the call at 0 ms is still in the chat at 33970–39620 ms.

## Stills

`stills/c_walk_700.png`, `stills/c_fly150_900.png`, `stills/c_fly250_900.png`, `stills/c_vr8_x3_700.png` and `stills/c_vr8_call_4000.png` (during the call, the spawn shell drawn): the capture of that name at that video ms.

# Video 19: role scenes (offense, defense, on flag)

`roles.sh` runs three scene_replay scenes on `katabatic_ta` (ctf, 7v7 with roles), each seen from its scorer's first-person view, checks every scored beat, writes nine step files, captures three clips and seven stills, all to `generated/advent/19/`.
`ROLES_CHECKS_ONLY=1 tools/capture/advent/19/roles.sh` runs the scenes and checks and stops before the captures.
The captures need a display. The HUD set is `cap`; times follow the rule of the Capper section.

## Cast

The cast of the Capper section, with these differences. Positions in mm.

| agent | difference |
|---|---|
| 0 Bastion (ego) | 5 % armor and no shield in `r_offense` (`--armor 5 --shield 0`); spawn (−317294, −536073), in `r_defense` (−307290, −542701), off Warden's laser line; `--slot 2` (chaingun) in `r_onflag` |
| 1 Vex | light, F1 + 15 m up the plateau edge (−304006, −526883), yaw −123.53, armor 10, shield 0; walks at 30 km/h (in `r_offense` stands until 3400, then is re-placed there at 30 km/h and walks) |
| 2 Warden | `r_defense`: `weapons=sword;pistol;impaler_m,slot=2` (Impaler M, then the pistol); `slot=2` (chaingun) in `r_onflag`; `r_offense`: (−322222, −529777), off Maul's line of fire at Bastion |
| 9 Maul | `r_offense`: (−309821, −530227), `weapons=sword;disc_launcher_m,slot=1` (Disc Launcher M); `r_defense`: (−313979, −531071), armor 5, shield 0; `r_onflag`: (−302700, −497757) |

## Scenes

| scene | actions | `--until` |
|---|---|---|
| `r_offense` | `--armor 5 --shield 0`, `--voice 1=VR1@0`, `--place 1=-304006,-526883,32000,-123.53,0,30@3400`, `1:look:-123.53,0@3400`, `1:move:f:4000@3400`, `9:aim_at:0@0`, `9:fire_hold:1000@5100` | 7000 |
| `r_defense` | `--speed 1=30`, `1:move:f:4000@0`, `2:aim_at:1@0`, `2:laser:300@100`, `2:aim_at:9@500`, `2:fire_hold:600@600`, `2:aim_at:1@1300`, `2:switch:1@1300`, `2:fire_hold:600@1750`, `2:move:f:2500@2500` | 5000 |
| `r_onflag` | `--slot 2 --speed 1=30`, `1:move:f:4000@0`, `0:aim_at:1@1500`, `0:fire_hold:800@1750`, `2:aim_at:1@1500`, `2:move:f:2500@2500` | 5000 |

The `r_defense` capture ends before Warden reaches the dropped flag; the return step check stays in the scene and the return is seen in `r_onflag`. Vex's `VR1` puts his grab clock's zero at 5000 ms, where he grabs (+900), so Maul's timer box shows "Vex grab 1s" counting to 0 before the grab.

## Checks

Before any capture; a failure prints `roles: scene <name>: <tag>: ...`. Each check is a score step on the tick of the event (`scene19_expect_event_step`).

| scene | check | step file |
|---|---|---|
| `r_offense` | trace line `voice 1 VR1` | none |
| `r_offense` | Vex +900 at the grab, 4920..5120 ms | `r_offense.grab.step` |
| `r_offense` | Maul +81 at `event death 9 0`, 5050..5250 ms | `r_offense.kill.step` |
| `r_defense` | Warden first step +10 (the spot), 90..290 ms | `r_defense.step` |
| `r_defense` | Warden +32 at `event death 2 9`, 590..790 ms | `r_defense.clear.step` |
| `r_defense` | Warden +50 at the grab, 1520..1720 ms | `r_defense.grab.step` |
| `r_defense` | Warden +272 at `event death 2 1`, 1720..1920 ms | `r_defense.capper.step` |
| `r_defense` | Warden +100 at the flag return, 3430..3630 ms | `r_defense.return.step` |
| `r_onflag` | Bastion +220 at `event death 0 1`, 1960..2160 ms | `r_onflag.capper.step` |
| `r_onflag` | Warden +100 at the flag return, 3320..3520 ms | `r_onflag.return.step` |

Run of the checks:

```
roles: scene r_offense: grab: agent 1 +900 at 5020 ms
roles: scene r_offense: kill: agent 9 +81 at 5150 ms
roles: scene r_defense: agent 2 +10 at 190 ms
roles: scene r_defense: clear: agent 2 +32 at 690 ms
roles: scene r_defense: grab: agent 2 +50 at 1620 ms
roles: scene r_defense: capper: agent 2 +272 at 1820 ms
roles: scene r_defense: return: agent 2 +100 at 3530 ms
roles: scene r_onflag: capper: agent 0 +220 at 2060 ms
roles: scene r_onflag: return: agent 2 +100 at 3420 ms
```

## Step files

`generated/advent/19/<scene>.<tag>.step` holds one line `<ms> <delta>`: the scene's recording ms of the event's tick and the scorer's step on it. `r_defense.step` is the spot step in the same format.

## Captures

HUD set `cap`, 1536x1080, config dir `generated/advent/19/config`.

| capture | scene | track | recording ms | beats inside (ms) | raw length |
|---|---|---|---|---|---|
| `r_offense.mp4` | `r_offense` | `r_pov9` (Maul) | 4300–6100 | grab 5020, kill 5150 | 1.82 s |
| `r_defense.mp4` | `r_defense` | `r_pov2` (Warden) | 0–3150 | spot 190, Impaler kill 690, grab 1620, pistol kill 1820 | 3.17 s |
| `r_onflag.mp4` | `r_onflag` | `r_pov0` (Bastion) | 1300–4200 | grab 1620, kill 2060, return 3420 | 2.92 s |

## Stills

`stills/r_offense_600.png` (recording 4900, before the grab, with "Vex grab" in Maul's timer box), `stills/r_offense_1000.png` (recording 5300, after the kill), `stills/r_defense_300.png` (the laser on Vex), `stills/r_defense_700.png` (after the Impaler kill), `stills/r_defense_2000.png` (after the pistol kill, the pistol in Warden's hands), `stills/r_onflag_950.png` (recording 2250, after the kill) and `stills/r_onflag_2200.png` (recording 3500, after the return): the capture of that name at that video ms.

# Video 19: lesson

`lesson.json` builds the narrated video `generated/advent/final/19.mp4` from the board, capper and role captures above.

## How to run

```sh
python3 tools/capture/advent/lesson.py 19 --dry-run
python3 tools/capture/advent/lesson.py 19 --kokoro <dir holding venv/ and models/>
```

`--dry-run` checks the texts and the capture lengths and prints the edit list; the render synthesizes the narration and writes `generated/advent/final/19.mp4`.

## Segments

| # | file | in-out ms | point | overlays (video ms, step file) |
|---|---|---|---|---|
| 1 | `b_ftdm.mp4` | 0-1500 | non-ctf modes | spotlight on the score and board from 800 |
| 2 | `b_ftdm.mp4` | 1500-3000 | non-ctf modes | spotlight on the score and board |
| 3 | `b_rabbit.mp4` | 0-2400 | non-ctf modes | box on the board |
| 4-6 | table, 1500 + 1000 + 1000 ms | | ctf (shared) | none |
| 7 | `c_walk.mp4` | 0-1500 | ctf (capper) | +300 at 780, `c_walk.step` |; say "Capper: grabbing score depends on speed."
| 8 | `c_fly150.mp4` | 0-1600 | ctf (capper) | +600 at 990, `c_fly150.step` |
| 9 | `c_fly250.mp4` | 0-1650 | ctf (capper) | +900 at 1030, `c_fly250.step` |
| 10 | `c_vr8_call.mp4` | 0-6000 | ctf (capper) | box on the timer row from 3000 |
| card | "a few moments later..." | 1500 | | silent |
| 11 | `c_vr8_x3.mp4` | 0-1650 | ctf (capper) | box to 1030, +2700 at 1030, `c_vr8_x3.step` |
| 12 | `c_vr8_x2.mp4` | 0-1650 | ctf (capper) | box to 1030, +1800 at 1030, `c_vr8_x2.step` |
| 13 | `c_vr8_x15.mp4` | 0-1650 | ctf (capper) | box to 1030, +1350 at 1030, `c_vr8_x15.step` |
| 14 | `r_offense.mp4` | 0-1800 | ctf (offense) | box to 720, +81 at 850 |; say "Offense: score depends on enemy flag vicinity and timing."
| 15 | `r_defense.mp4` | 0-3150 | ctf (defense) | +10 spot at 190, +32 kill at 690, +322 (50 + 272) at 1820 |; say "Defense: score rewards defense and returns."
| 16 | `r_onflag.mp4` | 1900-2900 | ctf (defense) | Warden +100 return at 2120 |
| 17 | `r_onflag.mp4` | 0-1900 | ctf (on stand) | +220 at 760 |; say "On stand: score depends on own flag vicinity and timing."
| coda | `b_ftdm.mp4` and `r_defense.mp4` | 0-3000 | design note | none |

## Lengths

`lesson.py 19 --dry-run` exits 0 with the texts unchanged; its clip list sums to 46.85 s before the narration holds and the cross-fades.
The length with the narration holds and the final ffprobe length of `generated/advent/final/19.mp4` are recorded after the render.
