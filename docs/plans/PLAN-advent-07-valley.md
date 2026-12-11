# PLAN-advent-07-valley: video 07 scenes 1–3 (omni ski, carving, boosting) with path lines

Status: ready
Pair: normal
Backlog source: the developer's video 07 brief, recorded in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 07: skiing", scenes 1–3; piece L-07-valley)
Concept sources: `guidance/unbound - movement.csv` rows "on ground: only ski, omnidirectional friciton minimization, not as effiecient as directional" and "on ground: direction + ski, cancel friction in certain direction, i.e. you can steer at the cost of speed". No deviation or under-playtest file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Footage for points 1–3 of the skiing lesson on `ubdev_ski_school`'s valleys. A core medium slides in from the valley head; a short carve at the foot sends it diagonally up the valley side.
- **Omni ski** (ski alone): the slope swings the path into a weave, shown from the rider and then from overhead with the path drawn as a line.
- **Carving:** ski + forward along the axis runs nearly straight; ski + left and ski + right each cut briefly up one side; ski + forward with the view following the natural curve.
- **Boosting:** the same curve plus jet, clearly faster. Then one overhead shot of all three valleys at once (core omni, deep carve, merc boost), each path in its faction colour.

## Scope

- In:
  - `scene07_looks` added to `tools/capture/advent/07/scene_lib.sh`;
  - `tools/capture/advent/07/valley.sh` (nine scene runs, twelve checks, eight captures, two path overlays);
  - eight tracks;
  - `SCENES.md` sections for scenes 1–3.
- Out:
  - scene 4 and the finale (merged);
  - `lesson.json` (L-07-asm);
  - any tool, map or game change.

## Current state

- **`tools/capture/advent/07/scene_lib.sh`** (merged with scene 4):
  - `scene07_setup SCRIPT` cds to the repo root, sources `config.sh`, sets `scene07_script`, `scene07_here=tools/capture/advent/07` and `scene07_out=generated/advent/07`, builds `//tools/scene_replay:scene_replay //src/unbound/app:main`, and writes `$scene07_out/config`.
  - `scene07_run NAME ARGS…` runs `scene_replay` on `ubdev_ski_school` with `--viewer 0`, writing NAME.replay.ubd, .digest and .trace.
  - `scene07_expect_trace NAME LINE` requires the whole line.
  - `scene07_capture NAME SCENE TRACK FROM TO HUD SIZE CONFIG` captures and muxes to `$scene07_out/NAME.mp4`.
- **`wall.sh`** shows the shape to follow: a `core=(…)` flag array, the runs, all checks, then `WALL_CHECKS_ONLY=1` to stop before the captures, then the captures.
- **Colours** (orchestrator run log `docs/reports/2026-12-11-advent-07.md` D3): armour colour follows the team.
  - Core is `--mode tdm --ego-team 1`; `--body-color` sets only the secondary colour.
  - Deep is team 2, and merc team 0. `scene_replay_args.hpp` rule 7 refuses only teams above the mode's team count, so team 0 is allowed in `tdm`.
- **Times:**
  - `--do` times are scene ms.
  - In `tdm` the trace starts after the pre-roll: its first `tick` line is 3020000000. Trace block k, the k-th `tick` line from 0, is the world after scene tick k, which is scene time 10·(k+1) ms and recording time 10·k ms (`scene_replay_run.hpp`). The `tick` value must never be read as scene time (probe `ski07-valley-3` failed exactly there).
  - Captures (`--capture-from/to`), track keys and `path_overlay --from` take recording ms = scene ms − 10.
- **Cameras** (D1, D2, D4 of the run log; `shell/camera_track.hpp`):
  - `follow @<ms> <id> eye <r,f,u> at <r,f,u>` frames on the agent's view yaw, offsets from the feet. It jumps when a `look` snaps the view yaw.
  - `chase` follows the agent's latest projectile, not the agent: do not use it.
  - `look_at @<ms> <id> eye <x,y,z>` is a fixed eye turning to the agent.
  - A body-relative camera cancels vertical motion on screen.
- **Path lines** (`tools/capture/advent/PATHS.md`):
  - a path shot's track is one `pose @0 … fov` key with no speed keys, captured at 60 fps and 100 %;
  - `path_project --trace RUN.trace --track SHOT.track.ubd --size WxH > POINTS`;
  - `path_overlay.py CAP.mp4 POINTS OUT.mp4 --from F --line ID:#RRGGBB …`;
  - a straight-down pose tilts 1°.

## Design

### Measurements (probes `ski07-valley-2`, scratch map, roam, BASE `bc5de27`; reproduced on the merged map in `tdm` by `ski07-valley-4`, BASE `b17e085`: all twelve check lines equal round 2's apart from the team field, sanity lines passed)

- **Slide-in:** spawn (−220000, 0), view along +x, ski from 0. The rider passes x −185000 at scene 4430 at 14.6 m/s.
- **Kick:** `look:35,0` + `move:f:400` at R = 4450, so K = 4850. Every carve starts above the 8 m/s gate.
- **Omni** (`v_omni`): crosses the valley axis at scene 7810 and 10950; max |y| 4.2 m.
- **Carve forward** (`v_fwd`, view along the axis): y drifts only from 0.9 to 4.8 m between K and scene 12450.
- **Side carves:** ski + left (`v_left`) stays above 8 m/s for 890 ms after K, ski + right (`v_right`) for 1270 ms. Then each runs on its legs up the side.
- **Curve-following carve** (`v_curve`, view yaw set every 50 ms to omni's velocity yaw): only 1.95 m further than omni at scene 12450, so the video makes no "further" claim.
- **Boost** (`v_boost`, the curve plus `jet:500@K`, its looks iterated twice on its own velocity): 18.5 against 13.4 m/s at scene R + 2400 (×1.38), max |y| 15.4 m, inside the valley.
- **Comparison** (`v_three`): omni at y +40 m, carve at 0, boost at −40 m. Each follows its solo path exactly (0 mm).

### `scene07_looks` (added to `scene_lib.sh`)

Header comment entry:

> `scene07_looks NAME FROM TO [PREFIX]`: prints, two lines per look, `--do` and `<PREFIX>look:<yaw>,0@<t>`. There is one look for each block k of `$scene07_out/NAME.trace` whose scene time t = 10·(k+1) is a multiple of 50 within [FROM, TO]. yaw = atan2(vy, vx) of agent 0's line in that block, in degrees, printed `%.1f`. For `mapfile -t`.

```bash
scene07_looks() {
    awk -v from="$2" -v to="$3" -v prefix="${4:-}" '
        BEGIN { r = 180 / 3.141592653589793; k = -1 }
        $1 == "tick" { k++; t = (k + 1) * 10 }
        $1 == "agent" && $2 == 0 && t % 50 == 0 && t >= from && t <= to {
            printf "--do\n%slook:%.1f,0@%d\n", prefix, atan2($8, $7) * r, t
        }' "$scene07_out/$1.trace"
}
```

Probe `ski07-valley-4` ran this function verbatim: 183 looks for 4850–13950, the first `look:18.2,0@4850`.

### Scenes (`valley.sh`)

```bash
core=(--mode tdm --ego-team 1 --suit medium --name "core medium" --body-color 55CDEB
    --effect-color 35B6A4)
kick=(--do look:0,0@0 --do ski:14000@0 --do look:35,0@4450 --do move:f:400@4450)
sp=(--spawn-xy -220000,0 --until 14000)

scene07_run v_omni "${core[@]}" "${sp[@]}" "${kick[@]}"
scene07_run v_fwd "${core[@]}" "${sp[@]}" "${kick[@]}" --do look:0,0@4850 --do move:f:9000@4850
scene07_run v_left "${core[@]}" "${sp[@]}" "${kick[@]}" --do look:0,0@4850 --do move:l:9000@4850
scene07_run v_right "${core[@]}" "${sp[@]}" "${kick[@]}" --do look:0,0@4850 --do move:r:9000@4850
mapfile -t la < <(scene07_looks v_omni 4850 13950)
scene07_run v_curve "${core[@]}" "${sp[@]}" "${kick[@]}" "${la[@]}" --do move:f:9000@4850
scene07_run v_boost0 "${core[@]}" "${sp[@]}" "${kick[@]}" "${la[@]}" --do move:f:9000@4850 --do jet:500@4850
mapfile -t lb0 < <(scene07_looks v_boost0 4850 13950)
scene07_run v_boost1 "${core[@]}" "${sp[@]}" "${kick[@]}" "${lb0[@]}" --do move:f:9000@4850 --do jet:500@4850
mapfile -t lb1 < <(scene07_looks v_boost1 4850 13950)
scene07_run v_boost "${core[@]}" "${sp[@]}" "${kick[@]}" "${lb1[@]}" --do move:f:9000@4850 --do jet:500@4850
mapfile -t la1 < <(scene07_looks v_omni 4850 13950 1:)
mapfile -t lb2 < <(scene07_looks v_boost1 4850 13950 2:)
scene07_run v_three "${core[@]}" --spawn-xy -220000,40000 --until 14000 \
    --agent "suit=medium,team=2,x=-220000,y=0,yaw=0,name=deep medium,body=F0783C,effect=F2C14E" \
    --agent "suit=medium,team=0,x=-220000,y=-40000,yaw=0,name=merc medium,body=F05252,effect=B82132" \
    "${kick[@]}" \
    --do 1:look:0,0@0 --do 1:ski:14000@0 --do 1:look:35,0@4450 --do 1:move:f:400@4450 "${la1[@]}" \
    --do 1:move:f:9000@4850 \
    --do 2:look:0,0@0 --do 2:ski:14000@0 --do 2:look:35,0@4450 --do 2:move:f:400@4450 "${lb2[@]}" \
    --do 2:move:f:9000@4850 --do 2:jet:500@4850
```

`v_boost0` and `v_boost1` only feed the boost's looks; they are not captured.

**Checks** (`scene07_expect_trace`, all before the first capture; the scene time in brackets is for `SCENES.md`):
```
v_omni   agent 0 1 -93959 30 -4458 14392 4229 -749 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 0 0 0            [10950]
v_omni   agent 0 1 -72169 3889 -4640 14606 174 -662 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 0 0 0           [12450]
v_fwd    agent 0 1 -67648 4758 -4442 15413 311 -646 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 999 19 -40      [12450]
v_left   agent 0 1 -170156 5916 1303 5905 4659 2539 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 116 857 501     [5740]
v_right  agent 0 1 -164795 -1061 -855 6325 -4853 260 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 112 -987 115   [6120]
v_curve  agent 0 1 -70217 6474 -3329 14559 1303 121 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 996 90 7        [12450]
v_boost0 agent 0 1 -29443 8104 -4283 19383 1699 207 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 996 88 10       [12450]
v_boost1 agent 0 1 -33798 11206 -1942 18417 2220 516 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 992 120 27     [12450]
v_boost  agent 0 1 -38474 13516 -386 17849 2462 267 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 991 136 17      [12450]
v_three  agent 0 1 -72169 43889 -4640 14606 174 -662 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 0 0 0          [12450]
v_three  agent 1 2 -70217 6474 -3329 14559 1303 121 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 996 90 7        [12450]
v_three  agent 2 0 -38474 -26484 -386 17849 2462 267 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 991 136 17     [12450]
```
The first column is the scene name, and the rest of the row is the line.

`valley.sh` stops after the checks when `VALLEY_CHECKS_ONLY=1`, as `wall.sh` does.

### Tracks (`tools/capture/advent/07/`, each with a leading comment in the style of scene 4's)

Track and capture times are recording ms (scene − 10). The kick's view snap is at recording 4440 and the carve's at 4840; every capture starts after the snap it would otherwise show in a `follow` or `pov` view.

- `s1_ride.track.ubd`: first person through the kick and the climb, then a cut to a follow camera behind and above (view yaw stays 35° for the whole omni run), the weave at double speed.
  ```
  pov     @0 0
  follow  @7440 0 eye 0,-7000,3000 at 0,5000,0 fov 70
  speed   @7440 200 ramp 200
  ```
- `s1_top.track.ubd` (path shot, omni):
  ```
  pose    @0 eye -135600,-1,98000 at -135600,0,-2000 fov 60
  ```
  - Straight down with the eye 1 mm toward −y, so yaw 90°: +y is the top of the frame and +x its right. The run goes left to right and the weave shows as up and down.
  - The ground there is about −2 m. The frame is 115 m wide (x −193 … −78 m) and 81 m tall.
  - The run, x −184.6 m (recording 4440) to −86.7 m (11440), fits with about 8 m to spare at each end; the weave's ±4.2 m is about ±56 px.
- `s2_follow.track.ubd` (forward, left and right carves; the view yaw is constant 0 after the snap):
  ```
  follow  @0 0 eye 0,-7000,3000 at 0,5000,0 fov 70
  ```
- `s2_side.track.ubd` (the curve-following carve and the boost):
  ```
  look_at @0 0 eye -142000,-22000,16000 fov 60
  ```
  - A fixed eye over the ridge on the −y side, about 16 m above the valley floor, turning to the rider.
  - The view yaw changes every 50 ms in these runs, so a `follow` camera would step at 20 Hz.
  - The rider runs from x −178.9 m to about −110 m (curve) or −106 m (boost) in the shot, 22–45 m from the eye.
- `s3_top.track.ubd` (path shot, the three valleys):
  ```
  pose    @0 eye -130000,0,152000 at -130000,0,-2000 fov 60
  ```
  - Straight down, yaw 0: +x is the top and +y the left, so the order reads left: omni, middle: carve, right: boost.
  - The frame is 178 m wide (y ±89 m) and 125 m tall (x −192.5 … −67.5 m).
  - The paths run from x −184.6 m to −101.1 m (omni), −99.9 m (carve) and −75.5 m (boost) by recording 10440. They lie within y +35.9 … +44.1 m, −0.5 … +5.7 m and −40 … −29.1 m.

### Captures

| name | scene | track | from–to (recording ms) | HUD | expected raw |
|---|---|---|---|---|---|
| `s1_ride` | `v_omni` | `s1_ride` | 4450–11440 | `keys` | about 5040 ms |
| `s1_top` | `v_omni` | `s1_top` | 4440–11440 | `no` | about 7016 ms |
| `s2_fwd` | `v_fwd` | `s2_follow` | 4860–7860 | `keys` | about 3016 ms |
| `s2_left` | `v_left` | `s2_follow` | 4860–6000 | `keys` | about 1156 ms |
| `s2_right` | `v_right` | `s2_follow` | 4860–6250 | `keys` | about 1406 ms |
| `s2_curve` | `v_curve` | `s2_side` | 4860–8860 | `keys` | about 4016 ms |
| `s3_boost` | `v_boost` | `s2_side` | 4860–8860 | `keys` | about 4016 ms |
| `s3_top` | `v_three` | `s3_top` | 4440–10440 | `no` | about 6016 ms |

All are 1536x1080 with config `config` (advanced bindings).

**Raw length rule** for `s1_ride`: 2990 + 133 (the 200 ms ramp at its 150 % average) + 1900 = 5023, plus frames. The coder records the ffprobe values and, for `s1_ride`, the raw span of the double speed.

**Path overlays**, after the captures (`bazel build //tools/path_project:path_project` in `valley.sh` after `scene07_setup`):
```
bazel-bin/tools/path_project/path_project --trace generated/advent/07/v_omni.trace --track tools/capture/advent/07/s1_top.track.ubd --size 1536x1080 > generated/advent/07/s1_top.points
python3 tools/capture/advent/path_overlay.py generated/advent/07/s1_top.mp4 generated/advent/07/s1_top.points generated/advent/07/s1_top_path.mp4 --from 4440 --line 0:#55cdeb --width 8
bazel-bin/tools/path_project/path_project --trace generated/advent/07/v_three.trace --track tools/capture/advent/07/s3_top.track.ubd --size 1536x1080 > generated/advent/07/s3_top.points
python3 tools/capture/advent/path_overlay.py generated/advent/07/s3_top.mp4 generated/advent/07/s3_top.points generated/advent/07/s3_top_path.mp4 --from 4440 --line 0:#55cdeb --line 1:#f0783c --line 2:#f05252 --width 8
```
The colours are each faction's `--body-color`: core 55CDEB, deep F0783C, merc F05252.

**Facts for the info texts**, written in `SCENES.md` (from the measurements above):
- omni crosses the valley floor twice in 6.5 s and stays within 4.2 m of the axis;
- carving forward runs nearly straight;
- the side carves hold 0.9 s (left) and 1.3 s (right) before the speed falls under 8 m/s;
- the curve-following carve ends only 2 m further than omni;
- the boost is 1.38 times as fast 2.4 s after the kick.

## Blast radius

- No Bazel target and no C++ or Python code changes.
- Ten files in `tools/capture/advent/07/`: `scene_lib.sh` (one function and its header lines), `valley.sh`, five tracks (`s1_ride`, `s1_top`, `s2_follow`, `s2_side`, `s3_top`) and `SCENES.md`. That is fewer than the eight captures because tracks are shared.
- About 50 coder turns.

## Derived data

None in the tree. The twelve checks pin today's kernel and map; a movement or map change stops `valley.sh` with its `expected` line.

## Acceptance criteria

- `scene_lib.sh` has `scene07_looks` as written, documented in its header. `wall.sh` still passes its checks (`WALL_CHECKS_ONLY=1 tools/capture/advent/07/wall.sh`).
- `valley.sh` runs the nine scenes with the plan's commands, then checks all twelve lines before the first capture. It makes the eight captures and the two `_path.mp4` overlays.
- The five tracks hold the plan's key lines; the comments are free.
- `SCENES.md` gains sections for scenes 1–3:
  - the scene commands in words and the checks;
  - the time rule (block k = scene 10·(k+1), recording 10·k);
  - the captures with their measured raw lengths, and the double-speed span of `s1_ride`;
  - the facts above;
  - the stills below with what each shows.
- Stills, extracted with `ffmpeg -ss` from the coder's captures and overlays:
  - `s1_ride` raw 500: first person, the view turned up the valley side, SKI lit; raw 4000: follow camera, the rider swung back toward the valley floor.
  - `s1_top_path` raw 6900: one blue line weaving left to right across the valley, its end under the rider.
  - `s2_fwd` raw 2500: the rider straight ahead down the valley, SKI and FWD lit.
  - `s2_left` raw 800: the rider climbing the left side, LEFT lit; `s2_right` raw 1000: climbing the right side, RIGHT lit.
  - `s2_curve` raw 3000 and `s3_boost` raw 3000: the rider in the same valley from the same eye. The boost rider is further down the valley, with JET lit in `s3_boost` until raw 500.
  - `s3_top_path` raw 5900: three lines, blue (left valley), orange (middle) and red (right), the red one longest.
  - The three riders in `s3_top_path` draw in core, deep and merc armour.
- **Stop rule** (no question needed): if the merc rider (team 0 in `tdm`) does not draw in merc armour, the coder stops after the stills and reports it; no workaround in this plan.
- **Framing fallback** (no question needed): if a rider in `s2_*` or `s3_boost` is under the key caps, raise the `follow` `up` from 3000 to 4500, or the `look_at` eye z from 16000 to 22000, and record it in `SCENES.md`. No other number changes.
- No file outside `tools/capture/advent/07/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-74 (video 07, valley footage):
1. With a display, run `tools/capture/advent/07/valley.sh` from the repo root. It ends without an `expected` line.
2. Open `generated/advent/07/s1_top_path.mp4`.
   - Correct: seen from straight above, a blue line grows under the medium as it swings up one side of the valley, back across the floor, up the other side and back.
   - Wrong: the line offset from the rider or ahead of it.
3. Open `s2_left.mp4` and `s2_right.mp4`.
   - Correct: with LEFT (RIGHT) lit the rider cuts up the left (right) side and slows.
   - Wrong: it slides sideways without turning.
4. Open `s3_top_path.mp4`.
   - Correct: three riders start together in three valleys. Blue (left) weaves, orange (middle) curves smoothly, red (right) curves and pulls far ahead.

## Sequencing

1. `scene07_looks` in `scene_lib.sh`; check that `wall.sh` with `WALL_CHECKS_ONLY=1` still passes.
2. The five tracks.
3. `valley.sh` runs and twelve checks; run it with `VALLEY_CHECKS_ONLY=1` and the checks pass.
4. `valley.sh` captures and path overlays; run the whole script and view the stills, applying the fallback if needed.
5. `SCENES.md`.

The tree stays green after every step (no target).

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; `scene07_looks` documented in the shared header.
- [x] Every number has a source (probes `ski07-valley-2` and `-4`, `PATHS.md`, the run log), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code, the run log or probe output read for this plan.
- [x] Manoeuvre premises carry probe results with passed sanity lines (`ski07-valley-4`: S1 the 06 s4 line, S2 round 2's omni line, S3 183 looks).
- [x] Playtest steps hold only what a human must see; P-REP-74 is free.
- [x] Scene, track and capture times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No dependency edge; no target.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: not touched.
- [x] Acceptance criteria cover every "In" scope line.
- [x] Open questions empty.
