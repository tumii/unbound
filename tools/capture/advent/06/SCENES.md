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
