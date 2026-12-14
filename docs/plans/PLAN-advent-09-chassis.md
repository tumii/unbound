# PLAN-advent-09-chassis: video 09 point 1 (choose your chassis), scenes 1a–1e

Status: ready
Pair: normal
Backlog source: `docs/backlog/advent-laerning-throwables.md` ("choose your chassis": bouncy, impact, sticky, mine, ground mine), refined in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 09: throwables", point 1 rows; piece L-09-chassis)
Concept sources: `guidance/unbound - weapons - public summary.csv`, "grenade slot weapons":
- "general": "grenades are built from a chassis and a payload; all fly the same trajectory";
- "(impact)": "explodes on impact";
- "(bouncy)": "explodes 2[s] after impact (or after max time), can be bounced from surfaces";
- "(sticky)": "explodes 2[s] after impact (or after max time), sticks to first surface";
- "(mine)": "stays where it is (does hover), no friend or foe detection, explodes on contact or damage".

No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Footage for point 1 of the throwables lesson: the five grenade chassis, each shown in one short clip.
- **1a–1c:** the CORE medium "Clear", on the ground off DEEP's flag stand, throws the same grenade through the stand's doorway three times. The DEEP heavy "HoF" stands in the corridor behind it. Only the chassis changes:
  - impact bursts on the corridor wall;
  - bouncy ricochets through the stand and bursts later;
  - sticky stays on the wall and bursts 2 s later.
- **1d–1e:** from the HoF's first-person view, it mines that doorway (a hovering mine, then a ground mine) and backs off; the Clear jets in from the hill and sets it off.

The plan also writes video 09's shared `scene_lib.sh`, which L-09-payload and L-09-deploy source.

## Scope

- In:
  - `tools/capture/advent/09/scene_lib.sh`;
  - `tools/capture/advent/09/chassis.sh`: five scenes, their checks, five captures;
  - two tracks: `pov.track.ubd`, `s1_tp.track.ubd`;
  - `tools/capture/advent/09/SCENES.md`: the point-1 sections.
- Out:
  - points 2 and 3 (L-09-payload, L-09-deploy);
  - `lesson.json` and the info texts (L-09-asm);
  - any game, map, HUD or tool change.

## Current state

- **Map** `dangerous_crossing_t2`; manifest `"rotate_quarter_turns": 1`, so world (x, y) = manifest (−y, x) (`src/unbound/world/map_compile_lib.cpp` `rotatePointQuarterTurns`).
  - The team-2 (DEEP) flag sits at (129217, 217161), z 110772.
  - Local frame of the stand, used below only for orientation: origin (129175, 217192); u along world (0.5, 0.8660); v along (−0.8660, 0.5). World yaw 150 faces +v, −30 faces −v.
  - The platform floor is at z 110772. Solid corner blocks fill |u| 4–14 m, |v| 4–14 m up to z 120.8 m.
  - **The doorways** are on the v faces, |u| ≤ 4 m, z 110.8–118.8 m. Each is a corridor (4 ≤ |v| ≤ 14 m) under a deck slab, leading to the open centre.
  - The v+ side outside: ground at z 92–100 m near the face, rising to a hill (z 110 m at v +32 m, 112.7 m at v +36 m).

  Source: the runway's "Stage measurements (L-09-stage)", rounds 1–7, and the manifest boxes.
- **Helpers to copy:** `tools/capture/advent/08/scene_lib.sh`. It defines `scene08_setup`, `scene08_run` (`--map "${scene08_map:-dangerous_crossing_t1}" --viewer 0`), `scene08_expect_trace` (`grep -qxF`), `scene08_capture` and `scene08_sweep`.
- **HUD sets** (`tools/capture/advent/config.sh` `advent_config`):
  - `keys`: the player layout with `keymap` and the `weapons` element. Its arm row's F badge lights while the arm key is held.
  - `no`: no HUD.
- **Time rule** (`tools/capture/advent/08/SCENES.md`): `--do` times are scene ms.
  - In `ctf` the trace starts after the pre-roll: its first `tick` line reads 3020000000, and a world at scene time P carries `tick` (P + 3010) ms.
  - Capture `--capture-from/to` and track keys take recording ms = scene ms − 10.
  - "At P" below is scene time P.
- **Track `fov`** is horizontal (`render/fov.hpp`; runway, L-08-flag). At 1536 × 1080 the half-angles are 35° horizontal and 26.2° vertical.
- **Rules the scenes show** (runway, "Video 09", game rules):
  - every chassis flies the same arc;
  - impact bursts on first contact; bouncy and sticky burst on their timer;
  - a mine arms 3 s (`k_mine_arm_delay_ns`) after it settles and bursts on contact.
- **Measurements:** probe `learn09-chassis-1`, BASE `e7e05a3` (`probes/learn09-chassis-1/output.txt`). It ran the exact `scene_replay --mode ctf --viewer 0` commands below, and its sanity row passed: the `scene_trace` run of 1a bursts at t 1580 at (123384, 225074, 113290), as round 7 measured.

## Design

### Measured scene results (`learn09-chassis-1`)

Times are scene ms. Agent 0 is the ego.
- **`s1a` (impact):**
  - the arm tap at 300 launches at 860;
  - the grenade bursts at 1580 at (123384, 225074, 113290), on the corridor's +u side wall, 2.5 m up and 5 m inside the doorway;
  - the HoF takes 47 (shield 500 → 453).
- **`s1b` (bouncy):** the same launch. The grenade bounces off that wall through the stand's centre and bursts at 2230 at (134350, 209666, 117952), high in the opposite corridor; no damage.
- **`s1c` (sticky):** the same launch. The grenade sticks at the impact point and bursts there at 3580; the HoF takes 47.
- **`s1d` (mine):**
  - the HoF's tap at 300 throws the mine. It settles at 1790, hovering at (119359, 223051, 111971), 1.2 m over the floor just inside the doorway, and arms at 4780;
  - the HoF backs out 2 s from 1000 and stands at (136853, 212685) facing the doorway;
  - the Clear jumps and jets in from the hill at 3500; the mine bursts at 5390, 1.07 m from it. The Clear takes 300 and lives; the HoF is untouched.
- **`s1e` (ground mine):**
  - the tap at 300 places the mine at 860, flat on the corridor floor at (118783, 223192, 110822); it arms at 3850;
  - the HoF backs out to (135121, 213685);
  - the mine bursts at 5400, 1.1 m from the Clear (300 damage, Clear alive, HoF untouched).
  - At 6440 the Clear runs on into the stand's centre and grabs the DEEP flag. That lies after the capture's end (6090), so it is not shown.
- **Margins** (runway rounds 3 and 7):
  - 1a–1c: pitch ±0.5° and the aim ±1 m along the doorway all keep the hit low in the corridor.
  - The Clear's start D = 3500, 4000 or 5000 gives the same burst 1890 ms after D.

### `scene_lib.sh` (09)

A copy of 08's with these changes:
- the prefix `scene09_`, and `$scene09_script` in failure messages;
- `scene09_here=tools/capture/advent/09`, `scene09_out=generated/advent/09`;
- `scene09_run` passes `--map "${scene09_map:-dangerous_crossing_t2}"`;
- `scene09_sweep` is kept unchanged, as `scene09_sweep`, since L-09-payload's turns will use it.

The header comment describes the five functions and the `scene09_map` variable, as 08's does.

### Scenes (`chassis.sh`)

Each scene runs through `scene09_run <name> --mode ctf <args>`, with `--do` order exactly as written. `CLEAR` is the Clear's loadout from `default.loadouts.cfg` loadout 8, with the grenade launcher in hand:
```
CLEAR = --suit medium --ego-team 1 --weapons sword,pistol,disc_launcher_s,grenade_launcher_m --slot 3
```

**`s1a`**, **`s1b`**, **`s1c`**: `G` is `impact:explosive`, `bouncy:explosive` and `sticky:explosive` respectively, and `U` is 4000, 4000 and 5000. The Clear stands on the ground off the v+ face (the developer's spot, ground z 101001). The HoF stands in the corridor at local (0, 6).
```
CLEAR --grenade G --spawn-xy 97060,219476 --until U
--do look:11.2,26.0@0 --do throw_hold:150@300
--agent suit=heavy,team=2,x=123979,y=220192,z=110772,yaw=-30,name=HoF
```

**`s1d`** (mine) and **`s1e`** (ground mine): the HoF is the ego. `G`, `SPAWN` and `P` are, respectively:
- `s1d`: `mine:explosive`, `122247,221192,110772`, −15 (local (0, 8));
- `s1e`: `ground_mine:explosive`, `120515,222192,110772`, −30 (local (0, 10)).

The Clear starts on the hill at local (0, 36).
```
--suit heavy --ego-team 2 --grenade G --spawn-xy SPAWN --until 7500
--do look:150,P@0 --do throw_hold:150@300 --do look:150,0@900 --do move:b:2000@1000
--agent suit=medium,team=1,x=97998,y=235192,yaw=-30,name=Clear
--do 1:look:-30,0@0 --do 1:jump@3500 --do 1:jet:900@3500 --do 1:thrust_z:u:450@3500 --do 1:move:f:3000@3500
```

### Checks

Whole trace lines (`scene09_expect_trace`), every one in the probe's output for exactly these commands. If one fails, the coder stops and reports it instead of re-pinning.

| scene | line |
|---|---|
| `s1a` | `event fire 0 0 grenade` |
| `s1a` | `event explosion 0 0 grenade 123384 225074 113290` |
| `s1a` | `event damage 0 1 47 explosion` |
| `s1b` | `event explosion 0 0 grenade 134350 209666 117952` |
| `s1c` | `event explosion 0 0 grenade 123384 225074 113290` |
| `s1c` | `event damage 0 1 47 explosion` |
| `s1d` | `deployable 1 0 mine 119359 223051 111971 1 1` |
| `s1d` | `event explosion 0 9223372041149743104 mine 119359 223051 111971` |
| `s1d` | `event damage 0 1 300 explosion` |
| `s1d` | `agent 0 2 136853 212685 110772 0 0 0 3500 500 4000 4 mortar 4 grenade 0 0 0 0 0 0 0` |
| `s1e` | `deployable 1 0 mine 118783 223192 110822 1 1` |
| `s1e` | `event explosion 0 9223372041149743104 mine 118783 223192 110822` |
| `s1e` | `event damage 0 1 300 explosion` |
| `s1e` | `agent 0 2 135121 213685 110772 0 0 0 3500 500 4000 4 mortar 4 grenade 0 0 0 0 0 0 0` |

In `s1d`/`s1e` the HoF's line shows that it reached its retreat point, 20 m from the mine, unhurt. The `deployable … 1 1` lines show the mine armed. A grep cannot pin an absence, so the bouncy's zero damage and the HoF's being untouched by the mine are recorded in `SCENES.md` from the probe, not checked.

### Tracks (`tools/capture/advent/09/`)

Each track starts with a comment saying what it shows, in the style of 08's. Recording ms throughout.

`pov.track.ubd`: first person of agent 0, used by every first-person capture of video 09.
```
pov     @0 0
```

`s1_tp.track.ubd`: behind the Clear's right shoulder, looking up past it at the doorway. The same track serves 1a, 1b and 1c, so the three clips differ only in the chassis. The grenade leaves the arm and flies into the doorway; the impact and the sticky burst are on the corridor's far wall, inside the doorway's frame.
```
follow  @0 0 eye 1500,-7000,4000 at 0,20000,8000 fov 70
```
The geometry (body frame: x right, y ahead along the view yaw, z up from the feet; `render/look_at.hpp` `bodyFramePoint`):
- the view looks 8.5° up;
- the doorway (its bottom about 9.8 m and its top 17.8 m over the Clear's feet, about 21 m ahead) sits about 3–18° above centre;
- the wall hit point sits about 6° above centre;
- the Clear's head and shoulders sit near the bottom edge, about 25° below centre.

Line of sight: from the Clear's spot the line to the hit point crosses the doorway plane at u −0.6 m, inside the 4 m half-width, so the burst is in view. The line to the HoF at (0, 6) crosses at u −4.9 m, behind the corner block, so the HoF is hidden from outside. That is the measured set-up; the damage line shows the HoF was hit.

### Captures

All use config dir `generated/advent/09/config`, size 1536x1080:

| name | scene | track | from–to (recording ms) | HUD | expected raw |
|---|---|---|---|---|---|
| `c1a` | `s1a` | `s1_tp` | 0–2300 | `keys` | about 2300 ms |
| `c1b` | `s1b` | `s1_tp` | 0–2900 | `keys` | about 2900 ms |
| `c1c` | `s1c` | `s1_tp` | 0–4300 | `keys` | about 4300 ms |
| `c1d` | `s1d` | `pov` | 0–6100 | `keys` | about 6100 ms |
| `c1e` | `s1e` | `pov` | 0–6100 | `keys` | about 6100 ms |

Each capture ends about 0.7 s after its burst (recording 1570, 2220, 3570, 5380, 5390). `c1e` ends before the Clear's flag grab (recording 6430). The coder records the ffprobe values in `SCENES.md`.

### `chassis.sh`

- `set -euo pipefail`; a header comment in the style of `08/throw.sh`;
- `source tools/capture/advent/09/scene_lib.sh`, then `scene09_setup chassis`;
- the five runs, then all fourteen checks, then the captures in table order;
- with `CHASSIS_CHECKS_ONLY=1` it stops after the checks with exit 0, as `throw.sh` does with `THROW_CHECKS_ONLY`.

### Blast radius

- No Bazel target and no C++ or Python code changes.
- Five new files, all in `tools/capture/advent/09/`: `scene_lib.sh`, `chassis.sh`, two tracks and `SCENES.md`. About 30–40 coder turns.

### Derived data

None in the tree. The checks pin today's kernel and map: a combat, arm, mine or map change stops `chassis.sh` with its `expected` line.

## Acceptance criteria

- The five files exist; the tracks hold the plan's key lines.
- `scene_lib.sh` defines `scene09_setup`, `scene09_run`, `scene09_expect_trace`, `scene09_capture` and `scene09_sweep`, and honours `scene09_map` (default `dangerous_crossing_t2`).
- `chassis.sh` runs the five scenes with the plan's commands, checks all fourteen lines before the first capture, and makes the five captures. `CHASSIS_CHECKS_ONLY=1 tools/capture/advent/09/chassis.sh` stops after the checks with exit 0.
- `SCENES.md` holds, for point 1:
  - the time rule;
  - the scene commands in words and the checks;
  - the measured results above (burst times and points, mine arming);
  - the captures with their measured raw lengths;
  - the stills below with what each shows.
- Stills, extracted with `ffmpeg -ss` from the coder's captures (raw ms = recording ms, no speed keys):
  - `c1a` at raw 400: the F badge lit; the Clear's upper body at the bottom of the frame; the doorway in the upper half;
  - `c1a` at raw 1580: the burst inside the doorway frame;
  - `c1b` at raw 1580: the grenade inside the doorway, no burst at the wall;
  - `c1c` at raw 2500: the sticky grenade lying on the corridor wall, no burst yet;
  - `c1c` at raw 3570: the burst on that wall;
  - `c1d` at raw 1000: the mine hovering in the doorway ahead;
  - `c1d` at raw 5380: the Clear at the mine and the burst;
  - `c1e` at raw 900: the ground mine on the corridor floor ahead;
  - `c1e` at raw 5390: the burst at the Clear.

  In every `c1a`–`c1c` still the doorway is in frame and not hidden by the key caps.
- **Framing fallback** (no question needed):
  - When the doorway's top is cut off in `c1a` at raw 1580, lower `s1_tp`'s look point to `at 0,20000,6000`.
  - When the Clear's shoulders are below the frame or hidden by the key caps, raise the eye to `eye 1500,-7000,5000`.
  - Each change is recorded in `SCENES.md`; no other number changes.
- No file outside `tools/capture/advent/09/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-89 (video 09, point 1 footage):
1. With a display, run `tools/capture/advent/09/chassis.sh` from the repo root. It ends without an error line.
2. Open `generated/advent/09/c1a.mp4`, `c1b.mp4` and `c1c.mp4` in turn, at normal speed.
   - Correct: three times the same throw over the Clear's shoulder into the stand's doorway. Then:
     - in `c1a` the burst comes the moment the grenade hits the inner wall;
     - in `c1b` it bounces on into the stand and the flash comes later, deeper inside;
     - in `c1c` it stays on the wall for 2 s before it bursts.
   - Wrong: the three throws fly different arcs, or a burst happens outside the doorway.
3. Open `c1d.mp4` and `c1e.mp4`.
   - Correct: the heavy places the mine in the doorway (hovering at chest height in `c1d`, flat on the floor in `c1e`) and backs off. The Clear flies in through the doorway and the mine bursts on it.
   - Wrong: the mine bursts before the Clear arrives, or the camera loses the doorway.

No existing step is superseded.

## Sequencing

1. `scene_lib.sh`.
2. The two tracks.
3. `chassis.sh` with the five runs and fourteen checks. Run it with `CHASSIS_CHECKS_ONLY=1`: the checks pass.
4. `chassis.sh` captures. Run it, view the stills, and apply the fallback if needed.
5. `SCENES.md`.

The tree stays green after every step (no target). L-09-payload and L-09-deploy source `scene_lib.sh` and start after this plan merges.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; `scene_lib.sh` functions documented as in 08.
- [x] Every number has a source (probe `learn09-chassis-1`, the runway's rounds 1–7), and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code, manifest or probe output read for this plan.
- [x] Manoeuvre premises carry probe results with passed sanity lines.
- [x] Playtest steps hold only what a human must see, in absolute terms; P-REP-89 is free.
- [x] Scene, track and capture times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No dependency edge; no target.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: not touched.
- [x] Acceptance criteria cover every "In" scope line.
- [x] Open questions empty.
