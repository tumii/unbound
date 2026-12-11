# PLAN-advent-07-wall: video 07 scene 4 (wall skiing) and the finale captures

Status: ready
Pair: normal
Backlog source: the developer's video 07 brief, recorded in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 07: skiing", scene 4 and finale rows; piece L-07-wall)
Concept sources: `guidance/unbound - movement.csv` row "on wall: forward + ski, wallrun/-slide (accelerate up to normal run speed, slide above)"; the leaky tube from `guidance/unbound - gametypes.csv` row "routes". No deviation or under-playtest file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Footage for point 4 of the skiing lesson and for its "... and shenanigans" finale.
- **Scene 4, wall skiing:**
  - a fast core medium slides off the valley head, jets into the floating wall of `ubdev_ski_school` at a shallow angle, locks and rides level: first person, then third person;
  - it jumps off and jets away;
  - a repeat climbs and descends on the side keys;
  - a slow medium locks too, and the lock's automatic jets drain its energy until it slides down the face and drops off.
- **Finale:** two full-screen captures of the developer's leaky-tube run on `ubdev_rolling_hills`.

## Scope

- In:
  - `tools/capture/advent/07/scene_lib.sh`, shared with L-07-valley;
  - `wall.sh` (three scenes, their checks, three captures);
  - `finale.sh` (two captures from the recorded replay);
  - five tracks;
  - `tools/capture/advent/07/SCENES.md` (scene 4 and finale sections).
- Out:
  - scenes 1–3 (L-07-valley);
  - `lesson.json` (L-07-asm);
  - any game, map or tool change;
  - path lines (scene 4 has none).

## Current state

- **Map** `ubdev_ski_school` (merged: `maps/ubdev_ski_school_source/`, listed in `maps/internal_maps.txt`; world equals manifest coordinates).
  - The floating wall is a structured box, centre (30000, −125000, 10750) mm, half extents (100000, 500, 6000). Its north face is at y −124500, running x −70000 … 130000, z 4750 … 16750.
  - The valley head falls toward +x and feeds the wall's run-in.
- **Helpers to copy:** `tools/capture/advent/06/scene_lib.sh`.
  - `scene06_setup` cds to the repo root, sources `tools/capture/advent/config.sh`, builds `//tools/scene_replay:scene_replay //src/unbound/app:main`, and writes the `advent_config` dirs.
  - `scene06_run NAME ARGS…` runs `scene_replay --out/--digest/--trace … --map katabatic_t2 --viewer 0`.
  - `scene06_expect_trace NAME LINE` matches a whole trace line (`grep -qxF`).
  - `scene06_capture NAME SCENE TRACK FROM TO HUD SIZE CONFIG` runs `./play --replay … --capture … --capture-track …` and then `tools/capture/mux.py`.
- **HUD sets** (`tools/capture/advent/config.sh`):
  - `keys`: the player layout with the key caps, without the minimap;
  - `ego`: the player layout without key caps;
  - `no`: no HUD.
- **Tracks** (`src/unbound/shell/camera_track.hpp` grammar, lines 76–83):
  - `pov @<ms> [<id>]`;
  - `chase @<ms> [<blend>] <id> eye <r,f,u> at <r,f,u> [fov]`, framed on the velocity, eye clipped against the map;
  - `pose`, `look_at @<ms> <id> eye <x,y,z>`;
  - `speed @<ms> <percent> [ramp <ms>]`: percent 5 … 400 in steps of 5 (`unbound/common/playback_speed.hpp`).
- **Times:** a trace's `tick` value is the scene time + 10 ms (scene tick k is written as tick (k + 1) × 10), and recording time is that tick − 10 (`tools/scene_replay/scene_replay_run.hpp`: the recording starts at the world after scene tick 0).
  - `--do …@<ms>`, `--until`, capture `--capture-from/--capture-to` and track times are scene / recording ms.
  - Trace ticks below are written `tick <ms>`, as the trace prints them.
- **Colours:** core medium `--body-color 55CDEB --effect-color 35B6A4` (`06/rest.sh`). In `roam`, ego team 0, the canonical capture scheme would otherwise draw MERC.
- **Finale replay:** `replays/20261211-120631-ubdev_rolling_hills-server-low.replay.ubd` in the main checkout (git-ignored).
  - Server, low fidelity, 39.9 s, one agent (id 0, medium), viewer 0, a world record every tick (`probes/ski07-tube-3/`, BASE `0fd1cd0`).
  - Batch 1 captures a playtest replay by path the same way (`tools/capture/advent/SHENANIGANS.md`).

## Design

### Measurements (probes `ski07-wall-5`, `-6`, BASE `0db9cae`, the merged map, no tree change)

- **Sanity:** every value of the scratch-map rounds `ski07-wall-3`/`-4` reproduces on `ubdev_ski_school`, and the video-06 s4 line reproduces.
- **Fast rider:**
  - It locks at tick 9840 at 37.5 m/s, feet at 7.4 m, rides level to tick 12840 (feet 7.0 m), jumps, and is 10 m off the face at tick 14090.
  - The steer run climbs from 7.2 m to a peak of 10.5 m (tick 12050) and is back at 7.8 m by tick 13240, locked throughout.
- **Slow rider, energy 40 %:**
  - The path to the lock equals the 100 % run's (same L = tick 2910, 8.3 m/s, feet 14.1 m).
  - The lock assist drains the 797 energy (about 130 per second) while the rider holds level at 14.4 m, empty at tick 10680 (a 7.8 s hang).
  - It then slides down the face and leaves it at tick 14330 (feet 3.2 m), landing below.
- **Rejected:** start energies of 5–30 % change the path (the lift jet runs short), and none hangs under 6.4 s (`ski07-wall-6`). The hang is therefore shown at 400 %, not shortened.

### `scene_lib.sh` (07)

A copy of 06's with these changes:
- the prefix `scene07_`, the name in failure messages `$scene07_script`;
- `scene07_here=tools/capture/advent/07`, `scene07_out=generated/advent/07`;
- `--map ubdev_ski_school` in `scene07_run`;
- only the `config` dir (advanced bindings; no `config_simple`);
- no `scene07_expect` (no digest checks), but `scene07_run` still writes the digest file.

The header comment describes the four functions as 06's does. L-07-valley sources the same file.

### Scenes (`wall.sh`)

Common flags for every run: `--mode roam --ego-team 0 --suit medium --name "core medium" --body-color 55CDEB --effect-color 35B6A4`. `--do` order exactly as written.

**`s4_fast`** (fast rider, level ride and jump):
```
--spawn-xy -232000,-100000 --until 14500
--do look:0,0@0 --do ski:22000@0 --do move:f:22000@0 --do jet:500@3610 --do look:-20,0@7220
--do jump@8000 --do jet:1500@8000 --do thrust_z:u:1500@8000 --do look:0,0@9840
--do attach:12840@0 --do jump@12840 --do look:40,0@12840 --do jet:1500@12840 --do thrust_z:u:1500@12840
```
Checks:
```
agent 0 0 -18277 -123689 7434 35478 -12154 -706 1500 500 738 3 disc_launcher_m 4 grenade 1 1 0 0 1000 0 -20
agent 0 0 138282 -110837 6481 40975 12814 -790 1500 500 500 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
```
These are the lock tick 9840 and tick 14340, after the jump.

**`s4_steer`** (fast rider, side keys; attach held, no jump):
```
--spawn-xy -232000,-100000 --until 13400
--do look:0,0@0 --do ski:22000@0 --do move:f:22000@0 --do jet:500@3610 --do look:-20,0@7220
--do jump@8000 --do jet:1500@8000 --do thrust_z:u:1500@8000 --do look:0,0@9840
--do attach:22000@0 --do move:r:300@10840 --do move:l:300@12040
```
Check (the peak, tick 12050):
```
agent 0 0 56331 -123905 10494 31981 26 139 1500 500 1847 3 disc_launcher_m 4 grenade 1 1 1 0 1000 0 4
```

**`s4_slow`** (slow rider, energy 40 %):
```
--spawn-xy -40000,-112000 --energy 40 --until 15400
--do look:-30,0@0 --do move:f:830@0 --do jump@830 --do jet:1200@830 --do thrust_z:u:1200@830
--do ski:22000@830 --do attach:22000@830 --do move:f:20000@2030 --do look:0,0@2910
```
Checks (the lock tick 2910, empty tick 10680, last locked tick 14330):
```
agent 0 0 -19432 -123564 14089 7217 -4049 961 1500 500 797 3 disc_launcher_m 4 grenade 1 1 1 0 991 0 132
agent 0 0 31499 -123905 14378 6157 27 10 1500 500 0 3 disc_launcher_m 4 grenade 1 1 1 0 1000 0 2
agent 0 0 53300 -123905 3238 5793 27 -5450 1500 500 0 3 disc_launcher_m 4 grenade 1 1 0 0 1000 0 2
```

The checks were measured without `--name`, `--body-color` and `--effect-color`. Those do not enter the trace or the step. If a check fails only after adding them, the coder stops and reports it instead of re-pinning.

### Tracks (`tools/capture/advent/07/`)

Each track starts with a comment saying what it shows, in the style of 06's.

`s4_fast.track.ubd`: first person through the lift and the first second of the lock; a cut to a chase camera on the open side (+y), behind and above, with the wall beside the rider; the level ride at double speed; at the jump a smooth blend to a fixed eye, and the rider jets away from it.
```
pov     @0 0
chase   @11000 0 eye -5000,-7000,2500 at 0,6000,0 fov 70
speed   @10500 200 ramp 200
speed   @12500 100 ramp 200
pose    @12850 smooth 500 eye 75000,-117000,10000 at 130000,-117000,8000 fov 70
```
- The chase "right" is −y while the rider moves +x, so eye right −5000 sits 5 m on the open side.
- At tick 12850 the rider is at (83335, −123859, 7013), so the fixed eye is about 8 m behind and 7 m to its side. At tick 14240 the rider is at (134207, −112094, 6558), 59 m ahead and 5 m left of the eye's line of sight: it shrinks into the distance.

`s4_steer.track.ubd`: the same chase camera; the climb and descent against the face.
```
chase   @0 0 eye -5000,-7000,2500 at 0,6000,0 fov 70
```

`s4_slow.track.ubd`: a fixed eye 24 m out from the face on the open side, turning to follow the rider.
- Before tick 3900 the speed is 100 %: the end of the lift and the lock.
- During the hang it ramps to 400 %, ramps down to 200 % just before the pool is empty, then returns to 100 % for the end of the slide and the drop.
```
look_at @0 0 eye 15000,-100000,13000 fov 70
speed   @3900 400 ramp 500
speed   @10000 200 ramp 300
speed   @14000 100 ramp 300
```
The rider stays 42–48 m from the eye between the lock (x −19.4 m) and the drop (x 53.3 m).

`finale_pov.track.ubd`: the developer's first person.
```
pov     @0 0
```

`finale_stay.track.ubd`: on the tube's axis at x 80 m, looking down the tube (+x); the rider loops away from it.
```
pose    @0 eye 80000,601000,153000 at 180000,601000,153000 fov 70
```

### Captures

| name | script | replay | track | from–to (recording ms) | HUD | size | expected raw |
|---|---|---|---|---|---|---|---|
| `s4_fast` | `wall.sh` | `s4_fast` | `s4_fast` | 7990–14240 | `keys` | 1536x1080 | about 5220 ms |
| `s4_steer` | `wall.sh` | `s4_steer` | `s4_steer` | 10700–13300 | `keys` | 1536x1080 | about 2616 ms |
| `s4_slow` | `wall.sh` | `s4_slow` | `s4_slow` | 2000–15300 | `keys` | 1536x1080 | about 6650 ms |
| `finale_pov` | `finale.sh` | the developer's | `finale_pov` | 12000–15000 | `ego` | 1920x1080 | about 3016 ms |
| `finale_stay` | `finale.sh` | the developer's | `finale_stay` | 15000–18000 | `no` | 1920x1080 | about 3016 ms |

All use config dir `generated/advent/07/config`.

**Raw length rule** (as `06/SCENES.md`, ramps at their average speed):
- `s4_fast`: 2510 + 133 + 900 + 133 + 1540.
- `s4_slow`: 1900 + 200 + 1400 + 100 + 1850 + 200 + 1000.
The coder records the ffprobe values in `SCENES.md`, with each span's raw start and end so L-07-asm can place the speed marks.

**Facts for the info texts**, written in `SCENES.md`:
- the fast rider locks at 37.5 m/s, 7.4 m up, and rides 3 s with its feet dropping 0.4 m;
- the steer run climbs 3.3 m on RIGHT and comes back down on LEFT;
- the slow rider locks at 8.3 m/s, hangs level 7.8 s while the lock's jets drain 797 energy, then slides 11 m down the face in 3.65 s and drops off.

### `wall.sh` and `finale.sh`

- `wall.sh`:
  - `set -euo pipefail`; its header comment in the style of `06/rest.sh`;
  - `source tools/capture/advent/07/scene_lib.sh`, then `scene07_setup wall`;
  - the three runs, then all six checks, then the three captures in table order.
- `finale.sh`:
  - `set -euo pipefail`; `cd "$(git rev-parse --show-toplevel)"`; source `tools/capture/advent/config.sh`;
  - `bazel build //src/unbound/app:main`; `advent_config generated/advent/07/config`;
  - R = `"$(git rev-parse --path-format=absolute --git-common-dir)/../replays/20261211-120631-ubdev_rolling_hills-server-low.replay.ubd"`. When R is not a file it prints `finale: missing <R>` to stderr and exits 1.
  - Each capture is `./play --config-dir generated/advent/07/config --replay "$R" --capture generated/advent/07/cap_<name> --capture-hud <HUD> --capture-size 1920x1080 --capture-track tools/capture/advent/07/<name>.track.ubd --capture-from <from> --capture-to <to>`, then `python3 tools/capture/mux.py generated/advent/07/cap_<name> generated/advent/07/<name>.mp4` (after removing the old `cap_<name>`).

### Blast radius

- No Bazel target and no C++ or Python code changes.
- Nine files, all in `tools/capture/advent/07/`: `scene_lib.sh`, `wall.sh`, `finale.sh`, five tracks and `SCENES.md`. About 40 coder turns.

### Derived data

None in the tree. The checks pin today's kernel and map: a movement or map change stops `wall.sh` with its `expected` line.

## Acceptance criteria

- The nine files exist. The tracks hold the plan's key lines; the comments are free.
- `wall.sh` runs the three scenes with the plan's commands, checks all six trace lines before the first capture, and makes the three captures.
- `finale.sh` makes the two finale captures and refuses a missing replay with `finale: missing <path>` and exit 1.
- `SCENES.md` holds, for scene 4 and the finale:
  - the scene commands in words and the checks;
  - the captures with their measured raw lengths and the raw spans of each speed change;
  - the facts above;
  - the stills below with what each shows.
- Stills, extracted with `ffmpeg -ss` from the coder's captures:
  - `s4_fast` at raw 1000: first person, the wall face ahead-right, JET and UP lit;
  - `s4_fast` at raw 2000 (first person, locked): the face close on the right, level;
  - `s4_fast` at raw 3200 (chase, double speed): the rider with the wall beside it, SKI and FWD lit;
  - `s4_fast` at raw 5000: the rider small and away from the wall.
  - `s4_steer` at raw 300 (RIGHT lit; the window is raw 140–440) and raw 1350 (rec 12050, the peak, higher on the face than at raw 0).
  - `s4_slow` at raw 1500 (locked high on the face), at raw 3600 (energy bar near empty) and at raw 6300 (below the wall's bottom edge or falling).
  - `finale_pov` at raw 2300 (the open tube's gap around the view).
  - `finale_stay` at raw 1500 (the rider inside the tube, ahead of the camera).

  In every still the named rider is in frame, except the finale POV, and is not hidden by the key caps.
- **Framing fallback** (no question needed):
  - When an `s4_fast` or `s4_steer` still shows the rider under the key caps, raise the chase `up` from 2500 to 4000 in both tracks and record it in `SCENES.md`.
  - When `s4_slow`'s rider is under the caps at raw 6300, raise the `look_at` eye z from 13000 to 18000.
  - No other number changes.
- No file outside `tools/capture/advent/07/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-73 (video 07, wall skiing and finale footage):
1. With a display, run `tools/capture/advent/07/wall.sh`, then `tools/capture/advent/07/finale.sh`, from the repo root of a checkout whose main checkout holds the replay. Both end without an error line.
2. Open `generated/advent/07/s4_fast.mp4`.
   - Correct: in first person the medium flies up off the slope toward the wall and settles beside it, riding level. The view cuts to behind and beside it, the wall on its right, and the ride runs fast. It jumps off to the left and jets away from a camera that stops.
   - Wrong: the camera inside the wall; the rider sliding down the face during the ride.
3. Open `s4_steer.mp4`.
   - Correct: with RIGHT lit the rider rises on the face, and with LEFT lit it sinks again, still attached.
4. Open `s4_slow.mp4`.
   - Correct: a slower medium locks high on the wall. Sped up, its energy bar empties while it holds level, then it slides down the face and falls off the bottom edge.
   - Wrong: it falls off before the bar is empty.
5. Open `finale_pov.mp4` and `finale_stay.mp4`.
   - Correct: first person, the rider runs fast through the closed tube into the open spiral. Then a camera inside the tube watches the rider loop away down the tube.

## Sequencing

1. `scene_lib.sh`.
2. The five tracks.
3. `wall.sh` with the three runs and six checks. Run it without the captures: the checks pass.
4. `wall.sh` captures; `finale.sh`. Run both, view the stills, and apply the fallback if needed.
5. `SCENES.md`.

The tree stays green after every step (no target). L-07-valley sources `scene_lib.sh`, so it starts after this plan merges, or creates the identical file in its own first step if this plan has not merged.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; `scene_lib.sh` functions documented as in 06.
- [x] Every number has a source (probes `ski07-wall-5`/`-6`, `ski07-tube-3`, the map manifest), and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code or probe output read for this plan.
- [x] Manoeuvre premises carry probe results with passed sanity lines.
- [x] Playtest steps hold only what a human must see, in absolute terms; P-REP-73 is free.
- [x] Scene, track and capture times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No dependency edge; no target.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: not touched.
- [x] Acceptance criteria cover every "In" scope line.
- [x] Open questions empty.
