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

## Lesson windows

- Splits: `s1_big` 100–3283, `s1_static` 100–1266, `s2_big` 100–1366.
- Grids: every tile `{"file": "<name>.mp4", "in_ms": 100}` with `duration_ms` 1000; the horizontal grid's centre is `"U"`.

## Stills viewed

Extracted with `ffmpeg -ss` into `generated/advent/06/stills/`.

| still | raw ms | what it showed |
|---|---|---|
| `s1_big_1950.png` | 1950 | the light high above the terrain, the roof edge far below at the bottom left; the key caps along the bottom, below the agent; nothing lit |
| `s1_big_2700.png` | 2700 | the light jetting forward and up, jet trails below it; UP, FWD and JET lit; UP, JUMP and JET labelled "RMB" (the caps' short name for Mouse Right), DOWN blank |
| `s1_static_0700.png` | 700 | the grid view: the light small above the roof's end, jetting, UP, FWD and JET lit |
| `s1_flu_0600.png`, `s1_u_0600.png`, `s1_bru_0600.png` | 600 | the light fully in frame above the roof end; `bru` displaced right of `u` and `flu` left |
| `s2_big_0900.png` | 900 | the medium from behind-left over the roof, jet beams up-left; JET, DOWN and RIGHT lit, DOWN labelled "LCtrl" (Left Ctrl), UP/JUMP "LShift"; the agent above the caps |
| `s2_f_0600.png`, `s2_b_0600.png`, `s2_d_0600.png`, `s2_bld_0600.png` | 600 | the medium fully in frame beside the far roof; `d` straight down, `bld` back-left-down |

No framing fallback was applied: neither big still shows the agent under the key caps.
