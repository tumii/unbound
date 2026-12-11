# Video 06, point 1: directional jetting (scenes 1 and 2)

`dir.sh` runs 28 scene_replay scenes on `katabatic_t2`, checks them, and writes 29 captures to `generated/advent/06/` (helpers in `scene_lib.sh`).

## Scenes

- **Stage:** team-1 base, south roof centre (−183034, −487377), roof top z 113036, facing yaw 90 (north).
- **Opener (every scene):** look 90,0 and jump at 0; look straight down and aim at the roof centre at 380; fire the disc launcher at 400 (disc jump, self-hit); look 90,0 again at 440 and aim at a point 10 km straight ahead (−183034, 9512623, 150000), within 0.5° of level forward for the whole flight, so the launcher arm points ahead while it jets. The aim moves no body: `s1_fu` with it reproduced its old line.
- **Scene 1, `s1_<tile>`:** "merc light", light suit, slot 2, team 0 in `roam` (`--ego-team 0`), colours F05252 / B82132, `--until 5400`. Jet A = 4240, apex 75.3 m above the roof.
- **Scene 2, `s2_<tile>`:** "deep medium", medium suit, slot 3, team 2 in `tdm`, colours F0783C / F2C14E, `--until 3300`. Jet A = 2150, apex 15.7 m above the roof.
- **Scene `s1_big`:** `s1_fu`'s keys held 1500 ms from 4240, `--until 5900`.
- **Scene `s2_big`:** `s2_rd`'s keys held 1500 ms from 2150, `--until 4300`. It touches the roof at 3430 (A + 1280) and slides to a stop, taking 182 armour of impact (1377 → 1195); the damage flash is part of the shot.
- **Tile keys:** 1000 ms from A of `jet`, then `move:f`/`move:b` for `f`/`b`, then `move:l`/`move:r` for `l`/`r`, then `thrust_z:u`/`thrust_z:d` for `u`/`d`, in that `--do` order. `u` and `d` alone have no move key.
- **Grid order:** top row forward, bottom row back, left column left, right column right, centre no horizontal key.

| grid | row 1 | row 2 | row 3 |
|---|---|---|---|
| scene 1 up | `flu fu fru` | `lu u ru` | `blu bu bru` |
| scene 2 horizontal | `fl f fr` | `l` U `r` | `bl b br` |
| scene 2 down | `fld fd frd` | `ld d rd` | `bld bd brd` |

## Checks

Before any capture, each scene's trace must hold its agent line at the end of the jet (A + 1000), exactly as listed in `dir.sh`; `s1_fu` also needs the digest lines `hits source="merc light" target="merc light" count=1 damage=500` and `final agent="merc light" alive=1 armor=500`, `s2_rd` the lines `hits source="deep medium" target="deep medium" count=1 damage=623` and `final agent="deep medium" alive=1 armor=1377`. `s1_big` must hold `agent 0 0 -187875 -476633 191188 -949 14304 361 500 0 105 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0` (5740, the jet end), `s2_big` `agent 0 2 -173270 -488348 113031 13419 -339 -279 1195 0 507 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0` (3650, on the roof). A failure prints `dir: scene <name>: expected '<line>'`. All 28 scenes and 32 checks passed.

## Captures and measured raw lengths (ffprobe)

| name | scene | track | from–to | HUD | size | config | raw length |
|---|---|---|---|---|---|---|---|
| `s1_big` | `s1_big` | `s1_big` | 0–5840 | `keys` | 1536x1080 | `config_simple` | 4266 ms |
| `s1_static` | `s1_fu` | `s1_grid` | 4040–5300 | `keys` | 1536x1080 | `config_simple` | 1266 ms |
| `s1_<tile>` × 9 | `s1_<tile>` | `s1_grid` | 4140–5340 | `no` | 1024x720 | `config` | 1216 ms each |
| `s2_big` | `s2_big` | `s2_big` | 1850–3650 | `keys` | 1536x1080 | `config` | 1816 ms |
| `s2_<tile>` × 17 | `s2_<tile>` | `s2_grid` | 2050–3250 | `no` | 1024x720 | `config` | 1216 ms each |

`config` is `advent_config` alone (default bindings); the `keys` HUD is the player HUD with the key caps and without the minimap; `config_simple` adds the simplified key scheme (`scene_lib.sh`). Tile captures start 100 ms before A, so `in_ms` 100 is the jet start.

## Cameras

Fits use the scene traces (agent feet z and head z + 1900, every 50 ms) and a pinhole model with horizontal fov. The model reproduces the 35° grid eye of the measured design exactly.

- `s1_grid`: `pose @0 eye -179981,-508376,195937 at -187467,-490302,191779 fov 60`. This is the nearest eye at azimuth 292.5° and 12° elevation (20.0 m from the target) that keeps every feet and head point of all nine up tiles, from 4240 to 5240, inside 80 % of a 1024x720 frame. At 12° the light shows against the far terrain. Points moving toward the camera still drift down the screen, but they now grow visibly as they come closer. Ground clearance: the eye sits at z 195.9 m, about 0.9 m horizontally from the 35° eye, which had 40 m or more of measured drop clearance (ground about 96 m there). So the estimated clearance is about 100 m; it was not measured by a drop run.
- `s1_big`: `follow @0 0 eye 1500,-6000,2500 at 0,5000,-1500 fov 70` behind and above the light; speed 100 % through the jump and the blast (fire 400), up to 200 % over 800–1000 (`speed @800 200 ramp 200`), back to 100 % over 3740–4240 (`speed @3740 100 ramp 500`), the apex. The 2x span is raw 800–2640.
- `s2_big`: `pose @1850 eye -187595,-516908,114548 at -177990,-488086,121870 fov 70`, fixed, the eye behind-left of the dive and below it (azimuth 251.6°, 13.6° below the target). Every sampled point from 1850 to 3700 stays inside ±0.8 horizontally and −0.6..+0.8 vertically, agents 63–75 px tall at 1080, clear of the key caps.

## Lesson windows

- Splits: `s1_big` 100–4266, `s2_big` 100–1816; `s1_static` is not used.
- Grids: every tile `{"file": "<name>.mp4", "in_ms": 100}` with `duration_ms` 1000; the horizontal grid's centre is `"U"`.

## Stills viewed

Extracted with `ffmpeg -ss` into `generated/advent/06/stills/`.

| still | raw ms | what it showed |
|---|---|---|
| `s1_big_450.png` | 450 | the disc blast: a bright glow on the roof under the light's feet, the light just above it; FIRE lit. The blast is in frame, so no framing fallback |
| `s1_big_3500.png` | 3500 | the light jetting forward and up, its launcher arm pointing ahead, not down; UP, FWD and JET lit |
| `s1_static_0700.png` | 700 | the 12° grid view: the light jetting against the terrain beside the tower, with UP, FWD and JET lit |
| `s1_flu_0600.png`, `s1_u_0600.png`, `s1_bru_0600.png` | 600 | the light fully in frame against the terrain; `flu` is left of `u` and `bru` is right of `u` and nearer |
| `s1_up_back_strip.png` | 200 / 600 / 1100 | rows `bu`, `bru`, `blu`: each light grows as it comes toward the camera (`bru` down-right, `blu` toward the left edge) and stays in frame |
| `s2_big_1500.png` | 1500 | the medium low over the roof at the end of its dive, the trail behind it, against the far terrain and sky; JET, DOWN and RIGHT lit; above the caps |
| `s2_f_0600.png`, `s2_b_0600.png`, `s2_d_0600.png`, `s2_bld_0600.png` | 600 | the medium fully in frame beside the far roof; `d` straight down, `bld` back-left-down |

No framing fallback was applied: the blast is in frame and neither big still shows the agent under the key caps.

# Video 06, points 2–4: hover, ground effect and dash (scenes 3–5)

`rest.sh` runs three scene_replay scenes on `katabatic_t2`, checks them, and writes three captures to `generated/advent/06/` (helpers in `scene_lib.sh`). Every capture is 1536x1080 with the `keys` HUD (`advent_config`'s `keys.hud.cfg`: the player HUD with the key caps, without the minimap) and config dir `config` (advanced bindings, the defaults), following agent 0.

## Scenes

- **Scene 3, `s3` (ctf, `--until 6400`):** "core heavy", heavy suit, team 1, colours 55CDEB / 35B6A4, spawned at (−177553, −486000) on the south roof, facing yaw 90 (the north roof). It runs forward 9.6 m toward the inner edge (run-only it would leave the roof at 1370, y −475305), jumps at 1270, and at the apex 1730 (1.05 m above the roof, over the gap) lets go of forward and holds jet alone for 8000 ms. The hover brakes it from 9.9 m/s at 1730 to 0.24 m/s at 3730; it stops at 4130, 1.14 m above roof height and 1.0 m from the flag stand (`ctf` puts the team-1 flag there), and hangs still until its energy is empty at 6040. Energy: 3990 at 1730, 2026 at 3730 (about 980/s braking), 1587 at 4230 to 267 at 5730 (880/s still).
- **Scene 4, `s4` (tdm, `--until 3260`), both on the north roof:** agent 0, "core medium" (medium, slot 3, team 1, 55CDEB / 35B6A4), on the roof centre (−172072, −439369) facing yaw 0. Agent 1, "deep medium" (medium, slot 3, team 2, F0783C / F2C14E), at (−163353, −439369), 0.8 m inside the roof's vertical +x edge, facing +x, with 300 ms of forward. Both jump at 0 and reach their apex together at 460, 1.055 m above the roof; at 560, 100 ms after it, both are 1.00 m above roof height with the same vertical speed, the deep medium 1.25 m past the edge (the porch roof 9 m below). From 560 both hold jet and up for 2000 ms.
- **Scene 5, `s5` (tdm, `--until 9150`), both on the south roof 10 m apart:** agent 0, "core medium", at (−191000, −492377); agent 1, "deep medium", at (−191000, −482377); both face yaw 0 (+x). Each disc-jumps: jump at 0, looks straight down and aims at its own spot on the roof at 380, fires at 400, looks level again at 440 and aims at a point 9.8 km ahead in its lane (z 130000). From the apex A = 2150 both hold forward for 4000 ms. The core medium taps jet for 60 ms at 2150 and again at 2300 with a dash at 2300; the deep medium holds jet for 2020 ms, from the first tap until the dash's overcharge ends (2300 + 1866.7, rounded up to 4170). The jetter is empty at 4140.

## Checks

Before any capture each scene's trace must hold these agent lines and its digest these lines, exactly as listed in `rest.sh`; a failure prints `rest: scene <name>: expected '<line>'`. All 13 checks passed.

- `s3`, trace: `agent 0 1 -177553 -462357 114174 0 48 12 3500 500 1676 …` (the stop, 4130), `agent 0 1 -177553 -462357 114174 0 0 0 3500 500 0 …` (empty, 6040); digest `final agent="core heavy" alive=1 armor=3500`.
- `s4`, trace at 2560: `agent 0 1 -172072 -439369 123158 0 0 7876 1500 500 7 …` and `agent 1 2 -154101 -439369 118748 3640 0 5412 1500 500 7 …`; digest `final agent="core medium" alive=1 armor=1500` and `final agent="deep medium" alive=1 armor=1500`.
- `s5`, trace: `agent 0 1 -148230 -491497 94487 17753 -348 457 1188 0 988 …` (the dasher landed, 4810), `agent 1 2 -136932 -478135 92351 23431 6171 -6414 1209 0 847 …` (the jetter past the dasher, 5350); digest `hits source="core medium" target="core medium" count=2 damage=812`, `hits source="deep medium" target="deep medium" count=2 damage=791`, `final agent="core medium" alive=1 armor=1188`, `final agent="deep medium" alive=1 armor=1209`. Only self-hits: the two blasts land 10 m apart, beyond the disc launcher M's 4.5 m splash.

## Captures and measured raw lengths (ffprobe)

| name | scene | track | from–to | raw length |
|---|---|---|---|---|
| `s3_hover` | `s3` | `s3_orbit` | 1170–6020 | 7033 ms |
| `s4_ground` | `s4` | `s4_static` | 0–2600 | 2616 ms |
| `s5_dash` | `s5` | `s5_look` | 0–5350 | 4950 ms |

## Cameras

- `s3_orbit`: `pose @0 eye -157610,-469400,117500 at -177553,-469400,114800 fov 70`, a fixed side view from east of the gap, 20 m out and 8° down, the heavy in the middle third of the frame from the jump to the push-in. From 3730, as the heavy comes to rest, `speed @3730 50 ramp 200` slows the replay to half speed and `orbit … smooth 800 0 radius 8000 height 4600 rate -125 phase 0 fov 70` pushes in to 8 m and turns round the hovering heavy: 2290 ms of recording to 6020, −286°, so the hover fan shows from every side. Raw speed span: slow from 2842 (ramp end) to the end.
- `s4_static`: `pose @0 eye -163104,-461866,123839 at -163104,-439369,119057 fov 60`, from south of the north roof, 12° down (azimuth 270, 23.0 m), fitted to both paths plus the roof centre and edge, agents 103–124 px; +x is to the right, so the core medium is on the left and the deep medium on the right.
- `s5_look`: `follow @0 1 eye 28000,3000,10191 at 5000,4000,1000 fov 60`, a camera that travels beside the jetter (agent 1, far lane, frame right = −y, forward = +x), 28 m south of it, 3 m ahead and 10.2 m up (20° down); the target is between the lanes, 4 m ahead and 1 m up. 28 m keeps both agents inside ±0.8 and −0.6..+0.8 from 2150 to 5350; at 5350 the landed dasher is at x −0.74. Speed 200 % to 1650, back to 100 % over 1650–1850, 50 % from 2050 (ramp 100) for the two jet taps, 100 % again from 2550 (ramp 100). Raw speed spans: fast 0–958, slow 1158–2224.
  - From 4500, `pose @4500 smooth 600 eye -152000,-510000,108000 at -141000,-485500,98000 fov 60`: the follow eye would sink into the north-facing slope south of the lanes from about scene 5140 (the jetter sinks 9.4 m while the ground under the eye rises about 16 m), so over 600 ms the camera blends from the follow eye (at 4500 about (−154330, −509559, 111914)) to a fixed eye near it, 108 m high, looking down at the landing area between the lanes. Every frame 277–296 of the capture shows both agents whole above the key caps, the slope and a strip of far ridge and sky at the top. An eye due south of the target (−141000, −514000, 110000) was tried and sits inside the terrain.

## Lesson windows

`s3_hover` 100–7033, `s4_ground` 100–2616, `s5_dash` 100–4950.

## Facts for the info texts

- Scene 3: from a plain jump the heavy brakes to a stop 1.0 m from the flag stand and hangs still for 1.9 s (4130–6040) until its energy is empty; the capture runs from 1170 (its window from the jump at 1270) to 6020, so the held frame still shows the hover fan.
- Scene 4: from the same jump on the same keys the medium over the roof climbs 9.1 m in 2 s, the one past the edge 4.7 m.
- Scene 5: the dash leads by up to 9.4 m (4.8 m at A + 500, 8.7 m at A + 1000, 9.4 m at A + 1500); the jet held for the dash's full price (its energy and the overcharge's lost regeneration) passes the dasher's x between 5000 and 5050, about 2.9 s after the taps, and lands 56.7 m out (5440) against the dasher's 43.3 m (4810).

## Stills viewed

Extracted with `ffmpeg -ss` into `generated/advent/06/stills/`.

| still | raw ms | what it showed |
|---|---|---|
| `s3_hover_sheet.png` | every 500 | contact sheet: the heavy leaving the roof edge in the first frame, in the middle third of the frame as it brakes with its streaks behind it, then the push-in and the orbit sweeping round it (front, side, back, side, front again) with the fan lit |
| `s4_ground_600.png` | 600 | both just above roof height: the core medium (left) over a cyan ground-effect pool, the deep medium (right) past the edge; JET and UP lit |
| `s4_ground_2500.png` | 2500 | the core medium high at the top left, the deep medium clearly lower on the right; JET and UP lit |
| `s5_dash_1350.png` | 1350 | the half-speed tap: the dasher in the cyan shell, the jetter above with its speed streaks; FWD lit |
| `s5_dash_3000.png` | 3000 | the dasher ahead to the right on the far side of the tower, the jetter behind on the left; FWD and JET lit |
| `s5_dash_4900.png` | 4900 | the fixed end view: the jetter (upper left) and the landed dasher (lower right), both whole over the slope, the base wall at the left; FWD lit |
| `s5_dash_last.png` | frames 277–296 (4617–4933), each viewed | both agents whole in every frame, clear of the caps, far ridge and sky at the top; the last frame is the held one |
| `s3_hover_last.png` | frame 421 (7017) | the held frame: the heavy over the stand with its hover fan lit; JET lit alone |

# Video 06: the lesson

`lesson.json` in this directory is the lesson file; `lesson.py` renders it from the captures in `generated/advent/06/`.

```sh
python3 tools/capture/advent/lesson.py 06
```

## Segments

Every split starts at `in_ms` 100; its `out_ms` is the capture's measured raw length.

| # | kind | capture | window (ms) | hold | point | marks |
|---|---|---|---|---|---|---|
| 1 | split | `s1_big` | 100–4266 | 1500 | 1 directional jetting | fast 800–2640 "x2" |
| 2 | grid | the nine `s1_*u` tiles | 100 for 1000 | 1000 | 1 | |
| 3 | split | `s2_big` | 100–1816 | 1500 | 1 | |
| 4 | grid | the eight sideways `s2_` tiles, `U` in the centre | 100 for 1000 | 1000 | 1 | |
| 5 | grid | the nine down `s2_*d` tiles | 100 for 1000 | 1000 | 1 | |
| 6 | split | `s3_hover` | 100–7033 | 1000 | 2 hover | fast 2750–7033 "x0.5" |
| 7 | split | `s4_ground` | 100–2616 | 1500 | 3 ground effect | |
| 8 | split | `s5_dash` | 100–4950 | 1500 | 4 dash | fast 100–960 "x2", fast 1160–2220 "x0.5" |

Texts (each line drawn as listed): segments 1–5 body "jet + direction:" / "apply force" / "in that direction"; notes 1 "simplified controls:" / "one key for" / "jump, jet and up", 2 "nine ways up", 3 "advanced controls:" / "individual keys for" / "jet, up and down", 4 "eight ways sideways", 5 "nine ways down"; segment 6 body "only jet, no direction: you brake to a stop and hover", note "energy burn depends" / "on required force"; segment 7 body "jet into a surface:" / "reflected jets push", no note; segment 8 body "jet (x2) + direction" / "a burst of speed" / "but at a cost", note "cyan shell shows" / "overcharged state" / "(more about that later)". Summary: the ground-effect row reads "near a surface: get pushed back".

## Render

`lesson.py 06 --dry-run` exited 0. The render exited 0 and printed `wrote generated/advent/final/06.mp4 (44581 ms)`, the `expected_length_ms`.

Segment lengths in ms (played span plus hold): 5666, 2000, 3216, 2000, 2000, 7933, 4016, 6350.

## Stills viewed

`keys_last_frames_sheet.png`: the last frame of each `keys` capture (`s1_big`, `s1_static`, `s2_big`; `s3_hover`, `s4_ground`, `s5_dash`): no minimap at the top left; the bars, weapons, key caps, speed gauges and compass are all there.

Extracted with `ffmpeg -ss` from the render into `generated/advent/06/stills/`.

| still | render ms | what it showed |
|---|---|---|
| `render_title.png` | 2500 | the title card: "today we learn about / jetting / in Unbound", the tagline ending under the end of the kicker |
| `render_grid_hold.png` | 10300 | the up grid's held end: all nine tiles still, each light at its own end point; panel "1 / 4", the three body lines, note "nine ways up" |
| `render_seg1_x2.png` | 4400 | segment 1 during the climb: the light jetting ahead, the fast mark and "x2" at the top right of the video area; the three body and three note lines |
| `render_seg8_x05.png` | 30467 | segment 8 during the taps: the dasher in the cyan shell, the jetter above; the fast-forward mark and "x0.5" at the top right; "4 / 4", "dash", the three body and three note lines |
| `render_summary.png` | 36467 | the summary card: heading "jetting in Unbound", four rows, the ground-effect row "near a surface: get pushed back" |
