# PLAN-advent-06-dir: video 06 scenes 1 and 2, directional jetting (scripts, tracks, captures)

Status: ready
Pair: normal (no C++; shell scripts, camera tracks and a notes file, judged from stills)
Backlog source: `docs/plans/PLAN-RUNWAY-advent-learn.md`, piece L-06-dir and the storyboard "Video 06: jetting" (scenes 1 and 2, the rules under the points table, "Stage measurements").
Concept sources: `guidance/unbound - movement.csv` rows "direction + jet, apply force vector in that direction" and the remark "'direction' is the linear combination of x,y and z-axis, meaning you can jet/dash in 26 different directions".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Waits for: `PLAN-advent-learn-keys-hud.md` merged (it adds the `keys` HUD set to `advent_config` and lights the key caps from the recorded inputs, after `PLAN-advent-learn-keys-data.md`).

## Goal

Video 06 teaches jetting in four points. This plan produces the footage of point 1, "directional jetting":
- **Scene 1:** a merc light disc-jumps from a roof and jets forward + up, shown big with the keys overlay, then again from a static camera, then as a 3 × 3 grid of the nine **up** directions.
- **Scene 2:** a deep medium jets down + right (big, with keys), then two 3 × 3 grids: the eight **horizontal** directions and the nine **down** directions.

One script, `tools/capture/advent/06/dir.sh`, runs the 26 scenes, checks each one against the measured numbers and writes 29 captures. The lesson file (piece L-06-asm) later cuts them into split and grid segments.

## Scope

- In:
  - `tools/capture/advent/06/scene_lib.sh`: sourced helpers for every video-06 script (setup, scene run, checks, capture). Piece L-06-rest reuses it.
  - `tools/capture/advent/06/dir.sh`: scenes 1 and 2.
  - Four tracks: `s1_big.track.ubd`, `s1_grid.track.ubd`, `s2_big.track.ubd`, `s2_grid.track.ubd`.
  - `tools/capture/advent/06/SCENES.md`: the scenes, checks, captures, measured raw lengths, the lesson windows, and the stills the coder viewed.
- Out:
  - `tools/capture/advent/06/lesson.json` and the final render (L-06-asm).
  - Scenes 3–5 (L-06-rest).
  - Any C++, `config.sh` or `lesson.py` change.
  - Committing captures: `generated/` stays untracked.

## Current state

- **Model:** `tools/capture/advent/05/feature.sh`:
  - `cd "$(git rev-parse --show-toplevel)"`, `source tools/capture/advent/config.sh`, `bazel build //tools/scene_replay:scene_replay //src/unbound/app:main`;
  - `advent_config "$config"`, then a `scene_replay` run with `--digest`/`--trace`;
  - `expect`/`expect_trace` functions (awk prefix match on the digest; `grep -qxF` on the trace) that print `feature: scene: expected '<line>'` and exit 1;
  - `capture()`: `./play --config-dir … --replay … --capture DIR --capture-hud SET --capture-track FILE --capture-from MS --capture-to MS`, then `python3 tools/capture/mux.py DIR OUT.mp4`.
- **Capture options** (`src/unbound/app/replay_capture.hpp:29–36`): `--capture-size WxH` (even, default 1920x1080), `--capture-hud` (the config dir's `<set>.hud.cfg`, default `video`), `--capture-track FILE`.
  - `applyCaptureColors` sets the canonical colour scheme (`replay_capture.hpp:120–124`): armour and effect are the team's canonical colours, so team 0 draws MERC, team 1 CORE and team 2 DEEP.
  - The player colour is 25 % of the agent's own tag mixed into the team's (`world/color_resolve.hpp:13,32–33`). So every scene gives its agents the faction's own player colour, which makes the mix exact.
  - The faction colours are in `world/team_palette.hpp:24–49`:

    | faction | player | effect |
    |---|---|---|
    | MERC | F05252 | B82132 |
    | CORE | 55CDEB | 35B6A4 |
    | DEEP | F0783C | F2C14E |
- **Config dir:** a config dir without `active.cfg` loads each domain's `default.<domain>.cfg` (`config/game_config.hpp:1112–1114`, `readActiveSelection`). `advent_config` copies `configs/default.*.cfg` into the dir (`tools/capture/advent/config.sh`), so editing the copied `default.input.cfg` changes the bindings a capture shows.
- **Key-cap labels** (`shell/hud_weapon_keys.cpp:37–59`): each label is the first bound binding:
  - UP from `bind_up`, `bind_up_jump`, `bind_up_jump_jet`;
  - JUMP from `bind_jump`, `bind_up_jump`, `bind_up_jump_jet`;
  - DOWN from `bind_down`, `bind_ski_down`;
  - JET from `bind_jet`, `bind_up_jump_jet`.
- **Key schemes** (`docs/KEYS.md`, first-start wizard): the "simplified" scheme binds `bind_up_jump_jet` = Mouse Right and `bind_ski` = Space, unbinds `bind_jet`, `bind_up_jump`, `bind_ski_down`, `bind_up` and `bind_down`, and sets `jet_down_enabled = false`, `attach_mode = hold`, `attach_with_ski = true`. "Advanced" is the defaults (`configs/default.input.cfg`: `bind_up_jump = Left Shift`, `bind_down = Left Ctrl`, `bind_jet = Mouse Right`).
- **Camera tracks** (`shell/camera_track.hpp:75–82, 136–166`):
  - `pose @ms eye x,y,z at x,y,z [fov deg]` is a fixed world eye, never clipped.
  - `follow @ms <id> eye r,f,u at r,f,u [fov]` is in the agent's frame from its view **yaw** only (pitch does not move it). Its eye is clipped against the map.
  - `speed @ms <percent> [ramp ms]`: percent in 5..400, a multiple of 5.
  - The track fov is horizontal (`tools/capture/advent/05/FEATURE.md`).
- **Raw length** of a capture = scene span / speed + one frame (05: a 300 ms span at 25 % gave 1216 ms). Clips start at `in_ms` 100 (ISSUE 26-12-06-01).
- **scene_replay modes** (`tools/scene_replay/scene_replay_args.hpp`): `roam` has no numbered teams, so a roam scene needs `--ego-team 0`; `tdm` has teams 1 and 2.
- **Stage:** `katabatic_t2`, team-1 base, south roof centre (−183034, −487377), roof top z 113036. The yaw toward the north roof is 90 (yaw 0 = +x, left = yaw + 90°). Runway section "Stage".

## Design

### Measured scenes (probe `learn06-stage-6`, `probes/learn06-stage-6/`, BASE `75d464d`)

All 26 tile runs reproduce round 4's direction rows exactly (26 of 26 MATCH); round 5 showed that the bystander of rounds 2–4 changes nothing. Probe `learn06-stage-8` re-ran rounds 6 and 7 unchanged at BASE `11f3053` (after the guided toggle: snapshot 86, new kernel hash), and both outputs are byte-identical to the earlier ones.

**Opener (every run):** aimed disc jump F = 400 from the south roof centre, yaw 90. **Jet:** 1000 ms of `jet` plus the tile's keys from A.

| scene | agent | mode | A (jet start) | apex position at A (trace) |
|---|---|---|---|---|
| 1 | "merc light", light, team 0 | `roam` | 4240 | (−186525, −489674, 188320): 75.3 m above the roof |
| 2 | "deep medium", medium, team 2 | `tdm` | 2150 | (−183381, −487899, 128739): 15.7 m above the roof |

**Tile keys.** A tile name is built from `f`/`b` (`move:f`/`move:b`), `l`/`r` (`move:l`/`move:r`) and `u`/`d` (`thrust_z:u`/`thrust_z:d`), and every tile also holds `jet`. A name without a horizontal letter (`u`, `d`) has no move key.

**Grid order mirrors the keys:**
- top row forward, bottom row back;
- left column left, right column right;
- centre: no horizontal key.

| grid | row 1 | row 2 | row 3 |
|---|---|---|---|
| scene 1 up | `flu fu fru` | `lu u ru` | `blu bu bru` |
| scene 2 horizontal | `fl f fr` | `l` U-tile `r` | `bl b br` |
| scene 2 down | `fld fd frd` | `ld d rd` | `bld bd brd` |

So scene 1 has 9 runs (`s1_<tile>`) and scene 2 has 17 (`s2_<tile>`). Scene 1's big shot and static re-view capture `s1_fu`; scene 2's big shot captures `s2_rd`.

**Command of run `s1_<tile>`** (`scene06_run` adds `--map katabatic_t2 --viewer 0` and the output, digest and trace paths):

```
--mode roam --ego-team 0 --suit light --slot 2 --name "merc light" --body-color F05252 --effect-color B82132
--spawn-xy -183034,-487377 --until 5400
--do look:90,0@0 --do jump@0 --do look:90,-89@380 --do aim_point:-183034,-487377,113036@380 --do fire@400 --do look:90,0@440
--do jet:1000@4240 [--do move:f|b:1000@4240] [--do move:l|r:1000@4240] --do thrust_z:u:1000@4240
```

**Command of run `s2_<tile>`:** `--mode tdm --ego-team 2 --suit medium --slot 3 --name "deep medium" --body-color F0783C --effect-color F2C14E --spawn-xy -183034,-487377 --until 3300`. Its `--do` actions:
- the same six opener actions;
- `jet:1000@2150`, then `move:f|b:1000@2150` and `move:l|r:1000@2150` when the tile has them;
- `thrust_z:u|d:1000@2150` when the tile has it.

The `--do` order is as written: opener, `jet`, forward/back, left/right, `thrust_z`.

**Checks.** Each run must have the exact trace line below: the agent at A + 1000, the end of the jet. `s1_fu` and `s2_rd` also check their digest lines.

Scene 1, at 5240:

```
s1_flu agent 0 0 -193244 -484530 189078 -12101 10542 1341 500 0 5 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0
s1_fu  agent 0 0 -187425 -483224 190410 -949 13074 3900 500 0 5 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0
s1_fru agent 0 0 -181690 -484523 189078 10244 10555 1341 500 0 5 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0
s1_lu  agent 0 0 -194546 -490275 190408 -14622 -632 3894 500 0 5 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0
s1_u   agent 0 0 -187425 -490275 193339 -949 -632 9592 500 0 5 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0
s1_ru  agent 0 0 -180388 -490275 190410 12763 -632 3901 500 0 5 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0
s1_blu agent 0 0 -193242 -496076 189078 -12093 -11782 1341 500 0 5 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0
s1_bu  agent 0 0 -187425 -497381 190408 -949 -14311 3895 500 0 5 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0
s1_bru agent 0 0 -181692 -496081 189078 10235 -11793 1341 500 0 5 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0
```

Scene 2, at 3150:

```
s2_fl  agent 0 2 -188316 -483511 123707 -9356 8816 -9848 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_f   agent 0 2 -183582 -481556 123707 -207 12597 -9849 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_fr  agent 0 2 -178862 -483511 123707 8948 8816 -9849 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_l   agent 0 2 -190267 -488199 123709 -13137 -339 -9847 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_r   agent 0 2 -176909 -488199 123707 12727 -339 -9848 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_bl  agent 0 2 -188316 -492965 123709 -9353 -9484 -9846 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_b   agent 0 2 -183582 -494915 123709 -207 -13267 -9846 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_br  agent 0 2 -178862 -492965 123707 8946 -9485 -9848 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_fld agent 0 2 -187447 -484383 119865 -7665 7123 -17285 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_fd  agent 0 2 -183582 -483516 118997 -207 8797 -18959 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_frd agent 0 2 -179736 -484382 119863 7255 7124 -17286 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_ld  agent 0 2 -188311 -488199 118998 -9336 -339 -18956 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_d   agent 0 2 -183582 -488199 117051 -207 -339 -22722 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_rd  agent 0 2 -178867 -488199 118997 8928 -339 -18958 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_bld agent 0 2 -187447 -492091 119865 -7664 -7794 -17283 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_bd  agent 0 2 -183582 -492960 118998 -207 -9466 -18955 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s2_brd agent 0 2 -179737 -492091 119865 7254 -7796 -17285 1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
```

Digest lines (prefix match):
- `s1_fu`: `hits source="merc light" target="merc light" count=1 damage=500` and `final agent="merc light" alive=1 armor=500`;
- `s2_rd`: `hits source="deep medium" target="deep medium" count=1 damage=623` and `final agent="deep medium" alive=1 armor=1377`.

What the rows say (for the info texts, not checked separately):
- the light's up tiles end 0.8–5.0 m above the apex and travel up to 10 m sideways;
- the medium's horizontal tiles sink 5.0 m;
- its down tiles drop 8.9–11.7 m and stay at least 4.0 m above the roof.

### Cameras

**Grid cameras** come from probe fits over the real poses. Each is the nearest eye at azimuth 292.5° from the target (behind and right of the agents, who face +y) and 35° elevation, fov 60. Every sampled feet and head point of every tile of its grid, every 50 ms over the jet second, stays inside 80 % of the frame. The ground drop under each eye found 40 m or more of clearance.

| track | eye | at | agent height at 720 / 1080 px | ground clearance |
|---|---|---|---|---|
| `s1_grid` | −179630,−509222,206118 | −187467,−490302,191779 | 49 / 73 px | 110 m |
| `s2_grid` | −176848,−504506,136177 | −183588,−488235,123845 | 89 / 134 px | 40 m |

- The rear three-quarter azimuth, 22.5° off the diagonal, gives every one of the nine horizontal directions a sideways component on screen (at least sin 22.5° = 0.38 of its speed). At 45° two diagonals would move straight into the depth.
- The runway's "static camera elevated over the right roof" is replaced by this eye: from over the other roof, the forward jet points straight at the camera.
- With the 35° look-down, scene 1's light shows the ground about 150 m behind it, which the developer asked for. Scene 2's frame holds the roof below the medium.
- The roof the agents start on is the south one for every scene; both roofs gave identical runs (runway "Stage").

**Big shots** are follow keys on agent 0, fov 70:
- `s1_big`: eye (1500, −6000, 2500) at (0, 5000, −1500). That is behind and above, looking down about 18°, so the roof falls away under the rising light and the forward-up jet runs ahead of the camera. The rise is shown at double speed:
  ```
  # s1_big.track.ubd: scene 1, the merc light's disc jump and its forward-up jet, from behind and above;
  # the rise at double speed, back to normal speed at the apex (4240).
  follow  @0 0 eye 1500,-6000,2500 at 0,5000,-1500 fov 70
  speed   @0 200
  speed   @3740 100 ramp 500
  ```
- `s2_big`: eye (−2000, −6000, 1500) at (1000, 4000, −1500), behind-left, so the down-right dive crosses the frame to the right:
  ```
  # s2_big.track.ubd: scene 2, the deep medium's down-right jet from behind-left, normal speed.
  follow  @1850 0 eye -2000,-6000,1500 at 1000,4000,-1500 fov 70
  ```
- Grid tracks, one line each after a comment line naming the scene:
  ```
  pose    @0 eye -179630,-509222,206118 at -187467,-490302,191779 fov 60
  ```
  (`s1_grid.track.ubd`) and
  ```
  pose    @0 eye -176848,-504506,136177 at -183588,-488235,123845 fov 60
  ```
  (`s2_grid.track.ubd`).
- `s2_big`'s first key is at 1850, the capture start. Before a track's first key the capture shows the replay's own first person (`camera_track.hpp:153–166`), and the capture starts there, so no frame shows it.

### Config dirs

- `generated/advent/06/config`: `advent_config` (advanced bindings: the defaults).
- `generated/advent/06/config_simple`: `advent_config`, then in its `default.input.cfg` and `player.input.cfg`:
  - `bind_up_jump_jet = Mouse Right`;
  - `bind_jet`, `bind_up_jump`, `bind_ski_down`, `bind_up` and `bind_down` set empty;
  - `bind_ski = Space`, `jet_down_enabled = false`, `attach_mode = hold`, `attach_with_ski = true`.

  One `sed -E` with these expressions does it:
  ```
  's/^bind_up_jump_jet = .*/bind_up_jump_jet = Mouse Right/'
  's/^bind_(jet|up_jump|ski_down|up|down) = .*/bind_\1 = /'
  's/^bind_ski = .*/bind_ski = Space/'
  's/^jet_down_enabled = .*/jet_down_enabled = false/'
  's/^attach_mode = .*/attach_mode = hold/'
  's/^attach_with_ski = .*/attach_with_ski = true/'
  ```
  The second expression cannot touch `bind_up_jump_jet`: its alternatives must be followed by " = ".
- So under `config_simple` the UP, JUMP and JET caps read "Mouse Right" and DOWN is blank. Under `config`, UP and JUMP read "Left Shift", DOWN "Left Ctrl" and JET "Mouse Right".

### Captures

All are written to `generated/advent/06/<name>.mp4` of the checkout (muxed by `mux.py`).

| name | scene | track | from–to | HUD | size | config | shows |
|---|---|---|---|---|---|---|---|
| `s1_big` | `s1_fu` | `s1_big` | 0–5300 | `keys` | 1536x1080 | `config_simple` | the whole disc jump (double speed), then 1 s of forward + up; caps JUMP at 0, FIRE at 400, then JET, UP, FWD |
| `s1_static` | `s1_fu` | `s1_grid` | 4040–5300 | `keys` | 1536x1080 | `config_simple` | the same second from the grid camera |
| `s1_<tile>` × 9 | `s1_<tile>` | `s1_grid` | 4140–5340 | `no` | 1024x720 | `config` | grid tiles |
| `s2_big` | `s2_rd` | `s2_big` | 1850–3200 | `keys` | 1536x1080 | `config` | 300 ms at the apex, then 1 s of down + right; caps JET, DOWN, RIGHT |
| `s2_<tile>` × 17 | `s2_<tile>` | `s2_grid` | 2050–3250 | `no` | 1024x720 | `config` | grid tiles |

- Tile captures start 100 ms before A, so `in_ms` 100 is the jet start in every tile.
- Expected raw lengths:
  - `s1_big` about 3280 ms: 3740 / 2 + 500 / 1.5 + 1060 + one frame;
  - `s1_static` about 1276;
  - tiles about 1216;
  - `s2_big` about 1366.

  The coder records the ffprobe values in `SCENES.md`.

**Lesson windows** for L-06-asm, written in `SCENES.md`:
- splits: `s1_big` from 100 to its floored raw length; `s1_static` from 100 to its floored raw length; `s2_big` from 100 to its floored raw length;
- grids: every tile `{"file": "<name>.mp4", "in_ms": 100}` with `duration_ms` 1000;
- the horizontal grid's centre is `"U"`.

### Scripts

`scene_lib.sh` (sourced; defines functions and runs nothing). The header comment documents each function, in the style of `config.sh`:
- `scene06_setup <script>`:
  - `cd` to the repo root;
  - `source tools/capture/advent/config.sh`;
  - set `scene06_script=<script>`, `scene06_here=tools/capture/advent/06` and `scene06_out=generated/advent/06`;
  - `bazel build //tools/scene_replay:scene_replay //src/unbound/app:main`;
  - write both config dirs.
- `scene06_run <name> <args…>`: `bazel-bin/tools/scene_replay/scene_replay --out "$scene06_out/<name>.replay.ubd" --digest "$scene06_out/<name>.digest" --trace "$scene06_out/<name>.trace" --map katabatic_t2 --viewer 0 <args…>`.
- `scene06_expect <name> <line>` (a digest line starts with it) and `scene06_expect_trace <name> <line>` (`grep -qxF`). On failure each prints `<script>: scene <name>: expected '<line>'` to stderr and exits 1.
- `scene06_capture <name> <scene> <track> <from> <to> <hud> <size> <config>`:
  - removes `$scene06_out/cap_<name>`;
  - runs `./play --config-dir "$scene06_out/<config>" --replay "$scene06_out/<scene>.replay.ubd" --capture "$scene06_out/cap_<name>" --capture-hud <hud> --capture-size <size> --capture-track "$scene06_here/<track>.track.ubd" --capture-from <from> --capture-to <to>`;
  - then `python3 tools/capture/mux.py "$scene06_out/cap_<name>" "$scene06_out/<name>.mp4"`.

`dir.sh` (`set -euo pipefail`; header comment as `05/feature.sh`'s: what it builds, the checks, the captures, the display need):
1. `source tools/capture/advent/06/scene_lib.sh` from the repo root (`cd "$(git rev-parse --show-toplevel)"` first), then `scene06_setup dir`.
2. Run all 26 scenes and all their checks before the first capture, so a moved scene stops the script before any capture time is spent.
3. Run the captures in table order.

The tile keys may be generated by a shell function from the tile name. The resulting `--do` list must equal the plan's order.

### Blast radius

- No Bazel target changes; `tools/capture/advent/BUILD.bazel` is not touched (the 05 scripts have no target either).
- No C++ header changes.
- Size: 7 new files in one directory (`scene_lib.sh`, `dir.sh`, four tracks, `SCENES.md`), one module (`tools/capture`). About 60 coder turns, most of them spent on the capture run (29 captures, a few minutes) and the stills.

### Derived data

None in the tree. The scene checks pin today's kernel. A later movement change that moves a run stops `dir.sh` with its `expected` line, and a re-tune plan follows. `generated/advent/06/` is rebuilt by the script.

## Acceptance criteria

- `tools/capture/advent/06/scene_lib.sh`, `dir.sh`, `s1_big.track.ubd`, `s1_grid.track.ubd`, `s2_big.track.ubd`, `s2_grid.track.ubd` and `SCENES.md` exist. The four tracks hold the plan's key lines (comments free).
- `scene_lib.sh` defines exactly the four functions above with the documented arguments and messages, and runs nothing when sourced. `bash -n` passes on both scripts.
- `dir.sh` runs 26 scenes with the plan's commands and checks every trace line and the four digest lines above before its first capture.
  - It makes the 29 captures of the table with their tracks, ranges, HUD sets, sizes and config dirs.
  - `config_simple` is made by the plan's sed and `config` by `advent_config` alone.
- `SCENES.md` holds:
  - the scenes (agents, commands in words, opener, tile keys and grid order);
  - the checks;
  - the captures table;
  - the measured raw length of each capture (ffprobe);
  - the lesson windows;
  - the still list below with what each showed.
- Stills (extracted from the coder's own captures with `ffmpeg -ss`; listed in `SCENES.md`):
  - `s1_big` at raw 1950: the light high above the roof with the roof far below, and the caps visible at the bottom;
  - `s1_big` at raw 2700: forward + up, with JET, UP and FWD lit, labelled with "Mouse Right" on UP and JET;
  - `s1_static` at raw 700;
  - `s1_flu`, `s1_u`, `s1_bru` at raw 600;
  - `s2_big` at raw 900: DOWN, RIGHT and JET lit, DOWN labelled "Left Ctrl";
  - `s2_f`, `s2_b`, `s2_d`, `s2_bld` at raw 600.

  In every grid still the agent is fully inside the frame. In every big still the agent is not covered by the key caps.
- No file outside `tools/capture/advent/06/` changes; `tools/run_tests.sh` and the three merge-gate scripts exit 0.

**Framing fallback** (written down so no question is needed):
- When a big-shot still shows the agent under the key caps, raise that track's eye `u` by 1000 and lower its `at` `u` by 1000, and record the change in `SCENES.md`.
- The grid eyes are not changed: their framing is measured.

## Test contract

None: no public function and no target. The scene checks in `dir.sh` are the regression net, and the stills are the review material.

## Playtest steps

P-REP-66 (video 06, directional jetting footage):
1. With a display, run `tools/capture/advent/06/dir.sh` from the repo root (a few minutes). It ends without an `expected` line.
2. Open `generated/advent/06/s1_big.mp4`, `s1_static.mp4` and `s2_big.mp4`.
   - **Correct:**
     - the merc light (red and cream) rises fast from the roof, slows at the top, then jets forward and up;
     - the caps show JUMP, then FIRE, then JET + UP + FWD, with UP, JUMP and JET named "Mouse Right";
     - in `s2_big` the deep medium (orange) dives down and to the right, the caps JET + DOWN + RIGHT, DOWN named "Left Ctrl".
   - **Wrong:** no caps; caps lit by nothing; white or cyan agents; the camera inside geometry.
3. Open a few tiles (`s1_bru.mp4`, `s2_bld.mp4`, `s2_d.mp4`): the agent moves in the tile's direction as the grid order promises (`bru`: backward, to its right and up; `bld`: backward, to its left and down; `d`: straight down), and stays fully in frame.
   - **Over-corrected:** tiles framed so tight that the agent leaves the frame in the corner tiles.

## Sequencing

1. `scene_lib.sh` (functions only). Sourcing it is harmless; nothing calls it yet.
2. The four tracks.
3. `dir.sh`: setup and the 26 runs with their checks. Run it with the capture part not yet written: all checks pass.
4. `dir.sh`: the captures. Run the whole script, then extract and view the stills, applying the framing fallback if needed.
5. `SCENES.md` with the measured raw lengths, the lesson windows and the stills.

The repository stays green after every step (no target). Disjoint from `PLAN-advent-learn-compose.md`. Starts after `PLAN-advent-learn-keys-hud.md` merges. `PLAN-advent-06-rest.md` starts after this plan merges, because it sources `scene_lib.sh`.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; the script functions are specified with arguments and messages.
- [x] Every number has a source:
  - coordinates and trace lines from `learn06-stage-6` (BASE `75d464d`, 26/26 MATCH against round 4);
  - colours from `team_palette.hpp`;
  - bindings from `KEYS.md` and `default.input.cfg`;
  - raw lengths from the 05 rule.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry probe results: camera fits over the real poses with 80 % margins, eye clearances 40–110 m by a drop run; the sanity lines passed.
- [x] P-REP-66 is free (P-REP-64 and 65 are the keys-hud and compose plans); all shot and track times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge; no Bazel target.
- [x] Blast radius filled in; 7 files, one directory.
- [x] No simulation change.
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
