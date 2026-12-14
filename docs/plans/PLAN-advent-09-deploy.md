# PLAN-advent-09-deploy: video 09 point 3 (or take a deployable), scenes 3a–3b

Status: ready
Pair: normal
Backlog source: `docs/backlog/advent-laerning-throwables.md` ("or take a deployable instead": marker, protector; the marker and protector scenes), refined in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 09: throwables", point 3 rows; piece L-09-deploy)
Concept sources:
- `guidance/unbound - weapons - public summary.csv` "deployables": "alternative to grenades, one takes all greande slots";
- "(marker)": "has target laser, marks enemies (one at a time) within certain range";
- "(protector)": "has beam gun, shoots down incoming projectiles within certain range/frequency".

No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Footage for point 3 of the throwables lesson. The DEEP heavy "HoF" swaps its grenades for a deployable and places it in the v+ doorway of its stand.
- **3a (marker):** the HoF places a marker in the doorway, backs off and hides in a side bay behind a corner block. The CORE medium "Clear" walks down the hill toward the stand. The HoF's first-person view shows the Clear marked, straight through the wall.
- **3b (protector):** the HoF places a protector in the doorway and backs off to the flag. The Clear fires four grenade-launcher shells at it from the hill. The protector shoots each one down outside the doorway. The first is in slow motion.

## Scope

- In, all in `tools/capture/advent/09/`:
  - `deploy.sh`: two scenes, nine checks, three captures;
  - three tracks: `s3a_pov.track.ubd`, `s3b_pov.track.ubd`, `s3b_tp.track.ubd`;
  - the point-3 sections of `SCENES.md`.
- Out:
  - `scene_lib.sh` (L-09-chassis);
  - points 1 and 2;
  - `lesson.json` (L-09-asm);
  - any game, map, HUD or tool change.

## Current state

- **Depends on L-09-chassis** (`PLAN-advent-09-chassis.md`): `tools/capture/advent/09/scene_lib.sh` with `scene09_setup`, `scene09_run`, `scene09_expect_trace` and `scene09_capture`. This plan starts after that one merges. It is independent of L-09-payload, except that both edit `SCENES.md` in separate sections.
- **Map and frame:** as in the chassis plan. `dangerous_crossing_t2`, the DEEP stand. Local frame:
  - origin (129175, 217192);
  - u along world (0.5, 0.8660), v along (−0.8660, 0.5);
  - `at(u, v) = (129175 + 0.5u − 0.866v, 217192 + 0.866u + 0.5v)`.

  What is where in that frame:
  - the floor is at z 110772 and the flag at (0, 0);
  - corner blocks fill |u| 4–14, |v| 4–14, up to z 120.8 m;
  - the v+ doorway is at |u| ≤ 4, v 14, z 110.8–118.8 m;
  - the corridor runs 4 ≤ v ≤ 14 under a deck slab whose underside is at z 118.77 m;
  - the side bay at u 4–9.3, |v| < 4 is open (measured: the HoF strafes into it and stops at u 9.3).
- **Time rule:** as in the chassis plan. `--do` times are scene ms; captures and track keys use recording ms = scene ms − 10.
- **Rules the scenes show** (from code):
  - a marker or a protector is placed 2 m ahead of the placer;
  - `stepMarker` (`src/unbound/physics/deployable_step.hpp`) marks the nearest hostile agent its emitter has line of sight to, within `Marker::range` (100 m, `unbound/common/weapon/marker.hpp`);
  - `stepProtector` targets the closest hostile large projectile within `Protector::track_radius` (10 m), the launcher shell included, and fires the `chaingun_s` row (`unbound/common/weapon/protector.hpp`);
  - track speed keys take a percent in steps of 5, up to 400 (`unbound/common/playback_speed.hpp`).
- **Measurements:** probe `learn09-deploy-1` searched the set-up; probe `learn09-deploy-2` (`probes/learn09-deploy-2/output.txt`) ran the exact commands below. Both are BASE `35139f2`. Both carried a probe-only trace line, `deployx <id> <marked> <tracked> <rounds>`, that today's trace does not have; no check below uses it. Sanity rows passed: 1d's mine burst, and the protector, marker and HoF lines of round 1.

## Design

### Measured scene results (`learn09-deploy-2`)

Times are scene ms.
- **`s3a`:**
  - the HoF's tap at 300 puts the marker down at 860 at (117051, 224192, 110872), local (0, 14), the doorway;
  - the marker marks the Clear from 860 to the end;
  - the HoF backs off from 1000 to 2500 and strafes right from 2500 to 3300. It ends in the side bay at (133418, 222627), local (6.83, −0.96), and turns to yaw 161 at 3300;
  - the Clear walks down the hill from 3500, from v 44 to v 23.4 at 6500;
  - on every tick from 3300 to the end, the straight line from the HoF's eye to the Clear passes through the corner block, and the Clear is marked;
  - from the HoF the Clear sits within 3° of the view's centre throughout.
- **`s3b`:**
  - the protector lands at 860 at (117051, 224192, 111272), local (0, 14);
  - the HoF backs off to (129789, 216785), local (0, −0.7), beside the flag;
  - the Clear on the hill at local (0, 40) aims at the flag 1.2 m over the floor and fires at 3500, 4200, 4900 and 5600;
  - each shell is destroyed 230 ms after its launch by the protector's first round (3740, 4440, 5140, 5840), at (109228, 228585, 113796), local (−0.25, 23.0), 9 m outside the doorway;
  - the protector fires 4 rounds per shell, 16 in all; the HoF is untouched;
  - without the protector (the control run, same commands without the tap), all four shells hit the HoF for 155, 155, 155 and 151. That run is not part of `deploy.sh`.

### Scenes (`deploy.sh`)

`CLEAR` is the agent spec `suit=medium,team=1,yaw=-30,weapons=sword;pistol;disc_launcher_s;grenade_launcher_m,slot=3,name=Clear`, written out in full in the commands below. Each scene runs through `scene09_run <name> --mode ctf <args>`, with `--do` order exactly as written.

**`s3a`** (the HoF at local (0, 12) in the corridor; the Clear on the hill at (0, 44)):
```
--suit heavy --ego-team 2 --arm-item marker --spawn-xy 118783,223192,110772 --until 8500
--do look:150,-30@0 --do throw_hold:150@300 --do look:150,0@900
--do move:b:1500@1000 --do move:r:800@2500 --do look:161,0@3300
--agent suit=medium,team=1,x=91070,y=239192,yaw=-30,weapons=sword;pistol;disc_launcher_s;grenade_launcher_m,slot=3,name=Clear
--do 1:look:-30,0@0 --do 1:move:f:3000@3500
```

**`s3b`** (the same HoF start; the Clear at (0, 40)):
```
--suit heavy --ego-team 2 --arm-item protector --spawn-xy 118783,223192,110772 --until 8000
--do look:150,-30@0 --do throw_hold:150@300 --do look:150,0@900 --do move:b:1500@1000
--agent suit=medium,team=1,x=94534,y=237192,yaw=-30,weapons=sword;pistol;disc_launcher_s;grenade_launcher_m,slot=3,name=Clear
--do 1:look:-30,0@0 --do 1:aim_point:129175,217192,112000@3000
--do 1:fire@3500 --do 1:fire@4200 --do 1:fire@4900 --do 1:fire@5600
```

### Checks

Whole trace lines (`scene09_expect_trace`), each from the probe's output for exactly these commands. If one fails, the coder stops and reports it, rather than re-pinning.

| scene | line |
|---|---|
| `s3a` | `deployable 1 0 marker 117051 224192 110872 100 0` |
| `s3a` | `agent 0 2 133418 222627 110772 0 0 0 3500 500 4000 4 mortar 1 marker 0 0 0 0 0 0 0` |
| `s3a` | `agent 1 1 108889 228821 99926 37 -31 -41 1500 500 2000 3 grenade_launcher_m 4 grenade 0 0 0 0 0 0 0` |
| `s3b` | `deployable 1 0 protector 117051 224192 111272 1500 0` |
| `s3b` | `event explosion 1 4294967296 launcher_grenade 109228 228585 113796` |
| `s3b` | `event explosion 1 4294967297 launcher_grenade 109228 228585 113796` |
| `s3b` | `event explosion 1 4294967298 launcher_grenade 109228 228585 113796` |
| `s3b` | `event explosion 1 4294967299 launcher_grenade 109228 228585 113796` |
| `s3b` | `agent 0 2 129789 216785 110772 0 0 0 3500 500 4000 4 mortar 0 protector 0 0 0 0 0 0 0` |

- In `s3a`, the `agent 0` line is the HoF at rest in the side bay, and the `agent 1` line is the Clear at the end of its walk.
- In `s3b`, the four explosion lines put every shell's burst at the same point, 9 m outside the doorway. The `agent 0` line is the HoF beside the flag with full armour (3500) and shield (500).
- The mark cannot be grepped from today's trace. `SCENES.md` records it from the probe, and the stills below show it.

### Tracks (`tools/capture/advent/09/`)

Each track starts with a comment saying what it shows, in the style of 08's tracks. All times are recording ms.

**`s3a_pov.track.ubd`:** the HoF's first person. The walk back and the strafe into the bay play at double speed (recording 1000–3500).
```
pov     @0 0
speed   @1000 200 ramp 200
speed   @3300 100 ramp 200
```

**`s3b_pov.track.ubd`:** the HoF's first person, looking down the corridor at the protector in the doorway. The first shell plays at 25 % from launch to burst (recording 3400–3900).
```
pov     @0 0
speed   @3400 25 ramp 100
speed   @3800 100 ramp 100
```

**`s3b_tp.track.ubd`:** a fixed eye in the corridor behind the protector, at local (2.5, 7), z 115.5 m. It looks out of the doorway at local (0, 22), z 112.5 m. Same speed keys as `s3b_pov`.
```
pose    @0 eye 124363,222857,115500 at 110122,228192,112500 fov 70
speed   @3400 25 ramp 100
speed   @3800 100 ramp 100
```
Geometry (local azimuths from the eye; the view points at 99.5° and is pitched 11.2° down; at 1536 × 1080 the half-angles are 35° horizontally and 26.2° vertically):
- the protector at (0, 14, 111.27) sits 10° left of centre and 18° below it;
- the burst point (−0.25, 23.0, 113.8) sits on the centre line, 5° above centre.

The eye is inside the corridor: |u| ≤ 4 and z under the deck slab's underside at 118.77 m.

### Captures

All captures use config dir `generated/advent/09/config` and size 1536x1080.

| name | scene | track | from–to (recording ms) | HUD | expected raw |
|---|---|---|---|---|---|
| `c3a_pov` | `s3a` | `s3a_pov` | 0–6000 | `keys` | about 4820 ms |
| `c3b_pov` | `s3b` | `s3b_pov` | 2500–6300 | `keys` | about 4820 ms |
| `c3b_tp` | `s3b` | `s3b_tp` | 2500–6300 | `no` | about 4820 ms |

Raw lengths:
- `c3a_pov`: 1000 + 133 + 1050 + 133 + 2500.
  - The marker lands at raw 850.
  - The HoF is in the bay at raw about 2180 (recording 3290).
  - The Clear is at v 33 at raw about 3810 (recording 4990).
- The `s3b` captures: 900 + 160 + 1200 + 160 + 2400.
  - The first shell leaves at raw 1060 (recording 3500).
  - It bursts at raw 1980 (recording 3730).
  - The other three burst at raw about 2950, 3650 and 4350.

The coder records the ffprobe values in `SCENES.md`.

### `deploy.sh`

- `set -euo pipefail`, and a header comment in the style of `08/throw.sh`;
- `source tools/capture/advent/09/scene_lib.sh`, then `scene09_setup deploy`;
- the two runs, then all nine checks, then the captures in table order;
- with `DEPLOY_CHECKS_ONLY=1` it stops after the checks with exit 0.

### Blast radius

- No Bazel target, and no C++ or Python changes.
- Five files, all in `tools/capture/advent/09/`: new `deploy.sh` and the three tracks, plus edits to `SCENES.md`.
- About 25–35 coder turns.

### Derived data

None in the tree. The checks pin today's kernel and map. A deployable, marker, protector, launcher or map change stops `deploy.sh` at its `expected` line.

## Acceptance criteria

- `deploy.sh` and the three tracks exist. The tracks hold the plan's key lines.
- `deploy.sh` runs the two scenes with the plan's commands, checks all nine lines before the first capture, and makes the three captures.
- `DEPLOY_CHECKS_ONLY=1 tools/capture/advent/09/deploy.sh` stops after the checks with exit 0.
- `SCENES.md` holds, for point 3:
  - the scene commands in words, and the checks;
  - the measured results above, including the mark (marker 1 marks the Clear from 860 on) and the control run's four hits;
  - the captures, with their measured raw lengths and speed spans;
  - the stills below, each with what it shows.
- Stills, extracted with `ffmpeg -ss` from the coder's captures:
  - `c3a_pov` at raw 1000: the marker standing in the doorway ahead;
  - `c3a_pov` at raw 3800: the corner block's wall filling the centre of the view, and the Clear's mark shown on it near the centre;
  - `c3b_pov` at raw 1500: the protector in the doorway ahead and the shell in flight beyond it;
  - `c3b_tp` at raw 1980: the burst outside the doorway, with the protector in the lower left of the frame;
  - `c3b_tp` at raw 4350: the fourth burst at the same point.
- **Framing fallback** (no question needed): if `c3b_tp` shows the eye inside geometry or the protector out of frame, move the eye to local (2, 8), z 115 m (`eye 123247,222924,115000`). The change is recorded in `SCENES.md`; no other number changes.
- If the `c3a_pov` still at raw 3800 shows no mark, the coder records that in `SCENES.md` and reports it. It does not change the scene.
- No file outside `tools/capture/advent/09/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: there is no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-91 (video 09, point 3 footage):
1. With a display, run `tools/capture/advent/09/deploy.sh` from the repo root. It ends without an error line.
2. Open `generated/advent/09/c3a_pov.mp4`.
   - Correct:
     - the heavy places a marker in the doorway and backs off into the side room;
     - it turns toward the wall;
     - the medium walking down the hill outside is shown marked through the wall, and stays marked while it walks.
   - Wrong: the mark is missing or flickers off while the medium is in the open on the hill.
3. Open `c3b_pov.mp4` and `c3b_tp.mp4`.
   - Correct: the protector in the doorway turns and shoots, and each of the four launcher shells bursts outside the doorway. The first is in slow motion. The heavy takes no damage.
   - Wrong: a shell bursts inside the stand.

No existing step is superseded.

## Sequencing

1. The three tracks.
2. `deploy.sh` with the two runs and nine checks. Run it with `DEPLOY_CHECKS_ONLY=1`: the checks pass.
3. The `deploy.sh` captures. Run it, view the stills, and apply the fallback if needed.
4. The point-3 sections of `SCENES.md`.

The tree stays green after every step (there is no target).

## Out of scope / follow-ups

- A trace field for a marker's mark (and a protector's rounds), so that a scene check can pin "marked" instead of recording it from a probe. That is a `tools/scene_viewer/scene_runner.cpp` change. The probe line `deployx <id> <marked> <tracked> <rounds>` (in `probes/learn09-deploy-2/probe.patch`) is one shape for it.

## Open questions

None.

## Ready checklist (planner)

- [x] There is no public function; the plan uses `scene_lib.sh` from L-09-chassis.
- [x] Every number has a source (probes `learn09-deploy-1` and `-2`). Every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code or from probe output read for this plan.
- [x] Every manoeuvre premise carries a probe result with a passed sanity line.
- [x] The playtest steps hold only what a human must see, in absolute terms. P-REP-91 is free.
- [x] Scene, track and capture times are multiples of 10 ms. No coder step says "with tests".
- [x] No dependency edge and no target.
- [x] The blast radius is filled in, and the plan fits the size limit.
- [x] Simulation invariants: not touched.
- [x] The acceptance criteria cover every "In" scope line.
- [x] Open questions are empty.
