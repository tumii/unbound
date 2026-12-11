# Video 06, point 1: directional jetting (scenes 1 and 2)

`dir.sh` runs 26 scene_replay scenes on `katabatic_t2`, checks them, and writes 29 captures to `generated/advent/06/` (helpers in `scene_lib.sh`).

## Scenes

- **Stage:** team-1 base, south roof centre (−183034, −487377), roof top z 113036, facing yaw 90 (north).
- **Opener (every scene):** look 90,0 and jump at 0; look straight down and aim at the roof centre at 380; fire the disc launcher at 400 (disc jump, self-hit); look 90,0 again at 440.
- **Scene 1, `s1_<tile>`:** "merc light", light suit, slot 2, team 0 in `roam` (`--ego-team 0`), colours F05252 / B82132, `--until 5400`. Jet A = 4240, apex 75.3 m above the roof.
- **Scene 2, `s2_<tile>`:** "deep medium", medium suit, slot 3, team 2 in `tdm`, colours F0783C / F2C14E, `--until 3300`. Jet A = 2150, apex 15.7 m above the roof.
- **Tile keys:** 1000 ms from A of `jet`, then `move:f`/`move:b` for `f`/`b`, then `move:l`/`move:r` for `l`/`r`, then `thrust_z:u`/`thrust_z:d` for `u`/`d`, in that `--do` order. `u` and `d` alone have no move key.
- **Grid order:** top row forward, bottom row back, left column left, right column right, centre no horizontal key.

| grid | row 1 | row 2 | row 3 |
|---|---|---|---|
| scene 1 up | `flu fu fru` | `lu u ru` | `blu bu bru` |
| scene 2 horizontal | `fl f fr` | `l` U `r` | `bl b br` |
| scene 2 down | `fld fd frd` | `ld d rd` | `bld bd brd` |

## Checks

Before any capture, each scene's trace must hold its agent line at the end of the jet (A + 1000), exactly as listed in `dir.sh`; `s1_fu` also needs the digest lines `hits source="merc light" target="merc light" count=1 damage=500` and `final agent="merc light" alive=1 armor=500`, `s2_rd` the lines `hits source="deep medium" target="deep medium" count=1 damage=623` and `final agent="deep medium" alive=1 armor=1377`. A failure prints `dir: scene <name>: expected '<line>'`. All 26 scenes and 30 checks passed.

## Captures and measured raw lengths (ffprobe)

| name | scene | track | from–to | HUD | size | config | raw length |
|---|---|---|---|---|---|---|---|
| `s1_big` | `s1_fu` | `s1_big` | 0–5300 | `keys` | 1536x1080 | `config_simple` | 3283 ms |
| `s1_static` | `s1_fu` | `s1_grid` | 4040–5300 | `keys` | 1536x1080 | `config_simple` | 1266 ms |
| `s1_<tile>` × 9 | `s1_<tile>` | `s1_grid` | 4140–5340 | `no` | 1024x720 | `config` | 1216 ms each |
| `s2_big` | `s2_rd` | `s2_big` | 1850–3200 | `keys` | 1536x1080 | `config` | 1366 ms |
| `s2_<tile>` × 17 | `s2_<tile>` | `s2_grid` | 2050–3250 | `no` | 1024x720 | `config` | 1216 ms each |

`config` is `advent_config` alone (default bindings); `config_simple` adds the simplified key scheme (`scene_lib.sh`). Tile captures start 100 ms before A, so `in_ms` 100 is the jet start.

## Cameras

Fits use the scene traces (agent feet z and head z + 1900, every 50 ms) and a pinhole model with horizontal fov. The model reproduces the 35° grid eye of the measured design exactly.

- `s1_grid`: `pose @0 eye -179981,-508376,195937 at -187467,-490302,191779 fov 60`. This is the nearest eye at azimuth 292.5° and 12° elevation (20.0 m from the target) that keeps every feet and head point of all nine up tiles, from 4240 to 5240, inside 80 % of a 1024x720 frame. At 12° the light shows against the far terrain. Points moving toward the camera still drift down the screen, but they now grow visibly as they come closer. Ground clearance: the eye sits at z 195.9 m, about 0.9 m horizontally from the 35° eye, which had 40 m or more of measured drop clearance (ground about 96 m there). So the estimated clearance is about 100 m; it was not measured by a drop run.
- `s2_big`: `pose @1850 eye -188713,-510817,119036 at -181124,-488049,124818 fov 70`, fixed. The at point is the midpoint of the jet (traces at 2150 and 3150) with its z raised by half the agent height. The eye is 24 m back along the behind-left direction (−2000, −6000) and 6 m above the roof (z 119.0 m). It is the nearest such eye that keeps every sampled point from 1850 to 3200 inside ±0.8 horizontally and between −0.6 and +0.8 vertically, which keeps the agent clear of the key caps. The agent's centre moves across the frame from (−0.12, +0.36) at the apex to (+0.15, −0.48) at 3200, which is down and to the right. Because the eye sits below the apex, the agent shows against the sky and the far terrain, not the roof.

## Lesson windows

- Splits: `s1_big` 100–3283, `s1_static` 100–1266, `s2_big` 100–1366.
- Grids: every tile `{"file": "<name>.mp4", "in_ms": 100}` with `duration_ms` 1000; the horizontal grid's centre is `"U"`.

## Stills viewed

Extracted with `ffmpeg -ss` into `generated/advent/06/stills/`.

| still | raw ms | what it showed |
|---|---|---|
| `s1_big_1950.png` | 1950 | the light high above the terrain, the roof edge far below at the bottom left; the key caps along the bottom, below the agent; nothing lit |
| `s1_big_2700.png` | 2700 | the light jetting forward and up, jet trails below it; UP, FWD and JET lit; UP, JUMP and JET labelled "RMB" (the caps' short name for Mouse Right), DOWN blank |
| `s1_static_0700.png` | 700 | the 12° grid view: the light jetting against the terrain beside the tower, with UP, FWD and JET lit |
| `s1_flu_0600.png`, `s1_u_0600.png`, `s1_bru_0600.png` | 600 | the light fully in frame against the terrain; `flu` is left of `u` and `bru` is right of `u` and nearer |
| `s1_up_back_strip.png` | 200 / 600 / 1100 | rows `bu`, `bru`, `blu`: each light grows as it comes toward the camera (`bru` down-right, `blu` toward the left edge) and stays in frame |
| `s2_big_0900.png`, `s2_big_strip.png` (raw 100, 400, 700, 1000, 1300) | | the medium against the night sky, travelling down and to the right across the frame to above the far terrain; JET, DOWN and RIGHT lit, DOWN labelled "LCtrl"; the agent always above the caps |
| `s2_f_0600.png`, `s2_b_0600.png`, `s2_d_0600.png`, `s2_bld_0600.png` | 600 | the medium fully in frame beside the far roof; `d` straight down, `bld` back-left-down |

No framing fallback was applied: neither big still shows the agent under the key caps.

# Video 06, points 2–4: hover, ground effect and dash (scenes 3–5)

`rest.sh` runs three scene_replay scenes on `katabatic_t2`, checks them, and writes three captures to `generated/advent/06/` (helpers in `scene_lib.sh`). Every capture is 1536x1080 with the `keys` HUD and config dir `config` (advanced bindings, the defaults), following agent 0.

## Scenes

- **Scene 3, `s3` (ctf, `--until 7960`):** "core heavy", heavy suit, team 1, colours 55CDEB / 35B6A4, spawned at (−177553, −478000) on the south roof, 1.6 m inside its inner edge, facing yaw 90 (the north roof). It jumps at 0 and holds jet, forward and up for 960 ms, then jet alone for 7000 ms from 960: the hover. `ctf` puts the team-1 flag on its stand (−177553, −463373) below the stop.
- **Scene 4, `s4` (tdm, `--until 3200`), both on the north roof:** agent 0, "core medium" (medium, slot 3, team 1, 55CDEB / 35B6A4), stands on the roof centre (−172072, −439369) facing yaw 0. Agent 1, "deep medium" (medium, slot 3, team 2, F0783C / F2C14E), starts at (−163353, −439369), 0.8 m inside the roof's vertical +x edge, facing +x; it jumps at 0 with 300 ms of forward and is 1.4 m past the edge at 600, with the porch roof 9 m below. From 600 both hold jet and up for 2000 ms.
- **Scene 5, `s5` (tdm, `--until 9150`), both on the south roof 10 m apart:** agent 0, "core medium", at (−191000, −492377); agent 1, "deep medium", at (−191000, −482377); both face yaw 0 (+x). Each disc-jumps: jump at 0, looks straight down and aims at its own spot on the roof at 380, fires at 400, looks level again at 440. From the apex A = 2150 both hold forward for 4000 ms. The core medium taps jet for 60 ms at 2150 and again at 2300 with a dash at 2300 (a double tap inside the 300 ms window); the deep medium holds jet for 1520 ms, the 120 of the two taps plus the medium's 1400 dash cost.

## Checks

Before any capture each scene's trace must hold these agent lines and its digest these lines, exactly as listed in `rest.sh`; a failure prints `rest: scene <name>: expected '<line>'`. All 16 checks passed.

- `s3`, trace: `agent 0 1 -177553 -470874 116963 0 10985 3133 3500 500 3030 …` (end of the forward jet, 960), `agent 0 1 -177553 -463483 119066 0 146 42 3500 500 1395 …` (the stop, 2680), `agent 0 1 -177553 -463457 119066 0 0 0 3500 500 0 …` (empty, 4270); digest `final agent="core heavy" alive=1 armor=3500`.
- `s4`, trace at 2600: `agent 0 1 -172072 -439369 126946 0 0 10319 1500 500 7 …` and `agent 1 2 -153957 -439369 117914 3640 0 5020 1500 500 7 …`; digest `final agent="core medium" alive=1 armor=1500` and `final agent="deep medium" alive=1 armor=1500`.
- `s5`, trace: `agent 0 1 -148230 -491497 94487 17753 -348 457 1188 0 988 …` (the dasher landed, 4810), `agent 1 2 -157219 -481518 97002 18647 207 1223 1191 0 1215 …` (the jetter landed, 4710); digest `hits source="core medium" target="core medium" count=2 damage=812`, `hits source="deep medium" target="deep medium" count=2 damage=809`, `final agent="core medium" alive=1 armor=1188`, `final agent="deep medium" alive=1 armor=1191`. Only self-hits: the two blasts land 10 m apart, beyond the disc launcher M's 4.5 m splash.

## Captures and measured raw lengths (ffprobe)

| name | scene | track | from–to | raw length |
|---|---|---|---|---|
| `s3_hover` | `s3` | `s3_orbit` | 0–5000 | 5016 ms |
| `s4_ground` | `s4` | `s4_static` | 0–2600 | 2616 ms |
| `s5_dash` | `s5` | `s5_look` | 0–5110 | 4716 ms |

## Cameras

- `s3_orbit`: `pose @0 eye -144315,-470671,114511 at -177553,-470671,108651 fov 70`, a fixed side view from east of the gap, 10° down, 33.8 m from the target; every feet and head point of the heavy from 0 to 3400 and the flag stand stay inside 80 % of the frame. The fixed view holds the heavy's stop (2680) for a full second, until 3680; from 3680, `orbit … smooth 800 0 radius 8000 height 4600 rate -45 phase 0 fov 70`: it starts on the fixed eye's side, so the blend is a push-in to 8 m, then it swings toward the heavy's right-rear. The orbit height stays 4600: the orbit still shows the heavy clear of the key caps.
- `s4_static`: `pose @0 eye -163014,-464311,126242 at -163014,-439369,120941 fov 60`, from south of the north roof, 12° down; +x is to the right, so the core medium is on the left and the deep medium on the right.
- `s5_look`: `follow  @0 1 eye 24000,3000,8735 at 5000,4000,1000 fov 60`, a camera that travels beside the jetter (agent 1, far lane, facing +x so its frame is fixed: right = −y, forward = +x). The eye is 24 m south of the jetter (14 m beyond the dasher's lane), 3 m ahead and 8.7 m up (20° down); the target is between the lanes, 4 m ahead and 1 m up. The jetter stays fixed on screen and the dasher (agent 0, near lane) pulls away to the right. Speed 200 % to 1650, back to 100 % over 1650–1850, 50 % from 2050 (ramp 100) for the two jet taps, 100 % again from 2550 (ramp 100). The camera stops with the jetter when it lands on top of the base wall (sim 4710, about raw 4300); the dasher lands about 100 ms later, further right on the ground below.

## Lesson windows

`s3_hover` 100–5016, `s4_ground` 100–2616, `s5_dash` 100–4716.

## Facts for the info texts

- Scene 3: the heavy stops 0.1 m from the stand, 23.0 m above the plate, and hovers without sinking for 1.6 s until its energy is empty.
- Scene 4: on the same keys the left medium climbs 13.9 m in 2 s, the right one 3.9 m.
- Scene 5: same energy (540 against 543 left at A + 1600); the dash leads by up to 9.4 m and lands 43.3 m out against 34.3 m.

## Stills viewed

Extracted with `ffmpeg -ss` into `generated/advent/06/stills/`.

| still | raw ms | what it showed |
|---|---|---|
| `s3_hover_0300.png` | 300 | the heavy just off the south roof's edge with its jet trail, the flag stand below in the gap; UP ("LShift"), FWD and JET ("RMB") lit |
| `s3_hover_2600.png` | 2600 | the fixed view: the heavy almost stopped high over the gap, its trails arcing back to the roof edge, the flag stand on its plate below it; JET lit alone |
| `s3_hover_3800.png` | 3800 | the start of the push-in toward the heavy hanging over the stand; JET lit alone |
| `s3_hover_4600.png` | 4600 | the orbit: the heavy from behind with its thruster fan and jet flame, well above the caps; JET lit alone |
| `s3_hold_strip.png` | 2700 / 3000 / 3300 / 3600 / 3900 | the fixed view: the heavy hangs in the same spot over the stand while the trails fade; at 3900 the push-in has begun |
| `s3_hover_strip.png` | 300 / 1300 / 2600 / 4300 / 4800 | jump, glide, stop over the stand, orbit |
| `s4_ground_0300.png` | 300 | the core medium standing on the roof (left), the deep medium in the air at the roof's edge (right); nothing lit |
| `s4_ground_2500.png` | 2500 | the core medium high at the top left, the deep medium low on the right; UP and JET lit |
| `s4_ground_strip.png` | 300 / 1000 / 1700 / 2500 (the capture ends at the jet end, 2600, inside the fitted frame) | the left medium pulling away upward from the right one |
| `s5_dash_1650.png` | 1650 | the dash: the dasher inside the cyan capsule with the white speed streaks, the jetter above and to the right with its own streaks; FWD and JET lit |
| `s5_dash_2700.png` | 2700 | the dasher clearly right of the jetter on the far side of the tower, both clear of each other and of the caps; FWD lit |
| `s5_dash_4500.png` | 4500 | both landed: the jetter on top of the base wall at the left, its shadow cast on the ground below it; the dasher further right on the ground, its shadow under its feet; FWD lit |
| `s5_dash_strip.png` | 800 / 1650 / 2200 / 2700 / 3500 / 4500 | the rise, the dash, the dasher drawing level and then pulling right, the landings |

In every still each named agent is in frame and clear of the key caps. No framing fallback was applied.

# Video 06: the lesson

`lesson.json` in this directory is the lesson file; `lesson.py` renders it from the captures in `generated/advent/06/`.

```sh
python3 tools/capture/advent/lesson.py 06
```

## Segments

| # | kind | capture | window (ms) | point |
|---|---|---|---|---|
| 1 | split | `s1_big` | 100–3283 | 1 directional jetting |
| 2 | grid | the nine `s1_*u` tiles | 100 for 1000 | 1 |
| 3 | split | `s2_big` | 100–1366 | 1 |
| 4 | grid | the eight sideways `s2_` tiles, `U` in the centre | 100 for 1000 | 1 |
| 5 | grid | the nine down `s2_*d` tiles | 100 for 1000 | 1 |
| 6 | split | `s3_hover` | 100–5016 | 2 hover |
| 7 | split | `s4_ground` | 100–2616 | 3 ground effect |
| 8 | split | `s5_dash` | 100–4716 | 4 dash |

`s1_static` is not used. Segments 1–5 share one body; segment 7 has no note.

## Render

The expected length is 30897 ms (`expected_length_ms`, printed by `lesson.py`). The render with `--out generated/advent/final/06.mp4` exited 0 and printed `wrote generated/advent/final/06.mp4 (30897 ms)`.

Rendered segment lengths in ms: 3183, 1000, 1267, 1000, 1000, 4917, 2517, 4617.

## Stills viewed

Extracted with `ffmpeg -ss` from the render into `generated/advent/final/`, one per segment plus the title and summary cards.

| still | render s | what it showed |
|---|---|---|
| `06_title.png` | 2.6 | the title card: "today we learn about / jetting / in unbound" in green |
| `06_seg1.png` | 4.8 | the light in the split view, "1 / 4", green "directional jetting", the shared body and the note |
| `06_seg2.png` | 6.9 | the 3 x 3 up grid, note "nine ways up" |
| `06_seg3.png` | 7.7 | the medium against the night sky, DOWN and JET lit, note "advanced: LCtrl jets down" |
| `06_seg4.png` | 8.8 | the sideways grid with the logo's U in the centre, note "eight ways sideways" |
| `06_seg5.png` | 9.7 | the down grid, note "nine ways down" |
| `06_seg6.png` | 12.8 | "2 / 4", "hover": the heavy with its jet trail above the roof edge, the flag stand below, note "it stops over the flag" |
| `06_seg7.png` | 15.5 | "3 / 4", "ground effect", no note: both mediums just above the roof with UP and JET lit; the core medium (left) over a cyan ground-effect pool on the roof, the deep medium (right) with a pale jet column and no pool |
| `06_seg8.png` | 19.5 | "4 / 4", "dash": the dasher and the jetter seen from the follow camera, note "near: dash (cyan shell). far: jet, same energy" |
| `06_summary.png` | 24.0 | the summary card: four rows, keys in green, bodies in white |
