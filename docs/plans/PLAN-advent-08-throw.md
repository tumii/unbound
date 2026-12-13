# PLAN-advent-08-throw: video 08 point 1 (throw and place), scenes 1a–1d

Status: ready
Pair: normal
Backlog source: `docs/backlog/advent-learning-arm-slot.md` ("windupthrowrelease" a–d), refined in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 08: arm slot", point 1 rows; piece L-08-throw)
Concept sources:
- `guidance/unbound - gunplay.csv` row "the arm slot": "your armor is equipped with a multi-function arm, usually used to toss grenades";
- `guidance/unbound - gunplay.csv` row "(vft) take the flag from me": "you can throw the flag like a grenade, making (e)-sport passes possible";
- `guidance/unbound - loadout.csv` row "very special: the arm slot" / "general": "... can not only toss grenades/deploy deployables but also carry the flag or return it".

No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Footage for point 1 of the arm-slot lesson ("arm key: wind up, throw on release"):
- **1a:** the "Clear" medium banks grenade-launcher shots into the flag stand and taps the arm key; the sticky leaves when the wind-up completes, while the launcher stays in hand.
- **1b:** from the other side it holds the arm key for 2 s and releases; the sticky kills the heavy that backed out of 1a's volley.
- **1c:** a light, a medium and a heavy place a mine, a marker and a protector with the same key.
- **1d:** a light throws the enemy flag out of the stand's upper door.

The plan also writes video 08's shared `scene_lib.sh`, which L-08-flag, L-08-weapon and L-08-grapple source.

## Scope

- In:
  - `tools/capture/advent/08/scene_lib.sh`;
  - `throw.sh`: four scenes, their checks, eight captures;
  - six tracks;
  - `tools/capture/advent/08/SCENES.md`: the point-1 sections, plus the F badge rectangle for L-08-asm's `boxes`.
- Out:
  - points 2–4, the design notes and the coda (L-08-flag, L-08-weapon, L-08-grapple);
  - `lesson.json` (L-08-asm);
  - any game, map or tool change.

## Current state

- **Map** `dangerous_crossing_t1`: world (x, y) = manifest (−x, −y). The team-1 flag stand is at (−168800, −163656), z 119486, inside the team-1 flag building, centre (−168375, −163277).
  - The building's long axis (local +y) points along world (−0.8732, 0.4873); local +x is (0.4873, 0.8732).
  - The lower tunnel (6 m wide and high, floor z 119486) runs along the axis; its doors are at ±14.4 m.
  - The upper tunnel's floor is at z 140486.
  - The team-1 bridge deck (z 99963) runs from (−122000, −113000) toward (−56000, −20000).

  Source: the runway's "Stage measurements (L-08-stage)", rounds 1, 2 and 9.
- **Helpers to copy:** `tools/capture/advent/07/scene_lib.sh`. It defines `scene07_setup`, `scene07_run` (`--map ubdev_ski_school --viewer 0`), `scene07_expect_trace` (`grep -qxF`), `scene07_capture` and `scene07_looks`.
- **HUD sets** (`tools/capture/advent/config.sh`):
  - `keys`: the player layout with `keymap`, without the minimap. It keeps the `weapons` element, whose arm row carries the F badge. That badge lights while the arm key is held (L-08-keys, merged).
  - `no`: no HUD.
- **Time rule** (`07/SCENES.md`, `tools/scene_replay/scene_replay_run.hpp`): `--do` times are scene ms. Trace block k is the world after scene tick k, at scene time 10·(k+1). Capture `--capture-from/to` and track keys take recording ms = scene ms − 10.
  - In `ctf` the trace starts after the pre-roll: its first `tick` line reads 3020000000, and block k's `tick` value is (3010 + 10·(k+1)) ms.
  - Below, "at P" means scene time P; the recording time is P − 10.
- **Arm key:** pressing commits a charge, and releasing launches on the first tick with the key up and the charge at or past spin-up (`unbound/game/arm.hpp` `k_arm_spinup_ns`, 0.5 s). A `throw_hold:150` tap therefore launches about 560 ms after the press.
- **Measurements:** probe `learn08-throw-1`, BASE `7634e70` (`probes/learn08-throw-1/output.txt`). It ran the exact `scene_replay --mode ctf` commands below. Sanity rows passed:
  - the stand z;
  - round 8's 1b row in `scene_trace`: death at 4770;
  - the same pre-roll (first tick 3020000000) in every scene.

## Design

### Measured scene results (`learn08-throw-1`)

- **`s1a`:**
  - the Clear's four GL-M shots (fired at 510/1010/1510/2010) bank off the −axis tunnel's wall and burst at 1740, 2260, 2800 and 3300;
  - the heavy on the stand takes 155, 155 and 141, and is left at armour 350, shield 49. It backs out from 2400, and the fourth burst (3300, at the stand) misses it;
  - it rests at (−174356, −159926) from 3500;
  - the arm tap pressed at 2600 launches at 3160 while `grenade_launcher_m` stays current. The pouch drops from 4 to 3;
  - the sticky bursts at 5600 at (−156063, −166793, 120942), on the face beside the −axis lower door.
  - Rejected: a retreat at 3400, where the fourth burst also hits (155 + 155 + 155 + 151).
- **`s1b`:**
  - the spammer's first three shots take the heavy to armour 350, shield 27 by 2250. The fourth, at 2590, takes it to shield 0 and armour 225;
  - the Clear presses the arm key at 200 and holds it to 2200; the sticky launches at 2270;
  - it deals 225 and kills the heavy at 4840. The 2-second hold changes only the launch tick: a tap at 1640 launches at 2200 and kills at 4770, with the same damage and burst point.
- **`s1c`:**
  - the three taps at 300/800/1300 put the mine down at 860, the marker at 1360 and the protector at 1860;
  - each rests 2 m ahead of its owner on the deck, exactly as round 9 measured: mine (−116213, −104845, 100013), marker (−113898, −101583, 100063), protector (−111583, −98321, 100463);
  - the mine arms between 1360 and 4000.
- **`s1d`:**
  - the light's tap at 300 throws the team-1 flag at 860 (`event flag thrown 0 1 2`);
  - the flag rests at (−188190, −125507, 106810) from 4280, as round 2 measured, on the slope 42.7 m from the building's centre.

### `scene_lib.sh` (08)

A copy of 07's with these changes:
- the prefix `scene08_`, and `$scene08_script` in failure messages;
- `scene08_here=tools/capture/advent/08`, `scene08_out=generated/advent/08`;
- `scene08_run` passes `--map "${scene08_map:-dangerous_crossing_t1}"`, so L-08-grapple sets `scene08_map=ubd_tutorial` before its runs;
- no `scene08_looks`.

The header comment describes the four functions and the `scene08_map` variable, as 07's describes its own.

### Scenes (`throw.sh`)

The Clear's flags are `LOADOUT` below (default.loadouts.cfg loadout 8's weapons and grenade). Each scene runs through `scene08_run <name> --mode ctf <args>`, with `--do` order exactly as written:
```
LOADOUT = --suit medium --weapons sword,pistol,disc_launcher_s,grenade_launcher_m --grenade sticky:explosive --slot 3
```

**`s1a`** (Clear, team 2, on the ground 26 m out along −axis and 10 m to the side; heavy, team 1, on the stand at 10 % armour):
```
LOADOUT --ego-team 2 --spawn-xy -150545,-184680 --until 6500
--do look:107.13,8.89@0 --do aim_point:-156085,-166700,121986@480
--do fire@500 --do fire@1000 --do fire@1500 --do fire@2000 --do throw_hold:150@2600
--agent suit=heavy,team=1,x=-168800,y=-163656,z=119486,yaw=-29.16,armor=10,name=hof --do 1:move:b:700@2400
```
Checks:
```
event damage 0 1 141 explosion
event explosion 0 3 launcher_grenade -168718 -163770 119526
event explosion 0 4 grenade -156063 -166793 120942
agent 0 2 -150545 -184680 117442 -7 48 -38 1500 500 2000 3 grenade_launcher_m 3 grenade 0 0 0 0 0 0 0
agent 1 1 -174356 -159926 119486 0 0 -32 350 49 4000 4 mortar 5 grenade 0 0 0 0 0 0 0
```

**`s1b`** (the heavy at 1a's retreat point; the spammer, a team-2 medium, on the −axis side; the Clear at axis +30 m, lateral −8 m):
```
LOADOUT --ego-team 2 --spawn-xy -198470,-155643 --until 7000
--do look:-11.70,10.09@0 --do throw_hold:2000@200
--agent suit=heavy,team=1,x=-174103,y=-160687,z=119486,yaw=-29.16,armor=10,name=hof
--agent suit=medium,team=2,x=-145102,y=-183136,weapons=sword;pistol;disc_launcher_s;grenade_launcher_m,grenade=sticky:explosive,slot=3,name=spam
--do 2:look:126.17,4.77@0 --do 2:aim_point:-157832,-165726,120486@480
--do 2:fire@500 --do 2:fire@1000 --do 2:fire@1500 --do 2:fire@2000
```
Checks:
```
event fire 0 0 grenade
agent 1 1 -174403 -160177 119486 0 0 0 225 0 4000 4 mortar 5 grenade 0 0 0 0 0 0 0
event damage 0 1 225 explosion
event death 0 1
event explosion 0 0 grenade -175052 -160190 120771
```

**`s1c`** (team 1 on the team-1 bridge, all facing along the deck toward the plateau, yaw 54.64):
```
--suit light --ego-team 1 --arm-item grenade --grenade ground_mine:explosive --spawn-xy -117370,-106476 --until 4000
--do look:54.64,-30@0 --do throw_hold:150@300
--agent suit=medium,team=1,x=-115055,y=-103214,yaw=54.64,arm=marker,name=mark
--do 1:look:54.64,-30@0 --do 1:throw_hold:150@800
--agent suit=heavy,team=1,x=-112740,y=-99952,yaw=54.64,arm=protector,name=prot
--do 2:look:54.64,-30@0 --do 2:throw_hold:150@1300
```
Checks:
```
deployable 1 0 mine -116213 -104845 100013 1 1
deployable 2 1 marker -113898 -101583 100063 100 0
deployable 3 2 protector -111583 -98321 100463 1500 0
```

**`s1d`** (a team-2 light carrying the team-1 flag, 7 m inside the +axis upper door):
```
--suit light --ego-team 2 --ego-flag 1 --spawn-xy -174488,-159866,140486 --until 5000
--do look:110.84,20@0 --do throw_hold:150@300
```
Checks:
```
event flag thrown 0 1 2
flag 0 1 dropped 0 -188190 -125507 106810
```

The checks are whole trace lines (`scene08_expect_trace`). Every one of them is in the probe's output for exactly these commands. If one fails, the coder stops and reports it instead of re-pinning.

### Tracks (`tools/capture/advent/08/`)

Each track starts with a comment saying what it shows, in the style of 07's. Recording ms throughout.

`pov.track.ubd`: first person of agent 0, used by every first-person capture.
```
pov     @0 0
```

`s1a_tp.track.ubd`: over the Clear's right shoulder, looking where it aims (the door). The launcher fires and the arm throws while the launcher stays in hand.
```
follow  @0 0 eye 1200,-3500,2200 at 0,6000,1500 fov 70
```

`s1a_in.track.ubd`: inside the lower tunnel, 12 m along +axis on its centre line (2.4 m inside the +axis door), 2.8 m over the floor, looking at the stand.
- The rounds bank in through the far door and burst at the stand.
- The heavy backs toward the camera and stops about 5 m in front of it.
```
pose    @0 eye -178853,-157430,122300 at -168800,-163656,120200 fov 70
```

`s1b_tp.track.ubd`: behind the Clear's left shoulder, looking past it at the +axis lower door. It plays at 200 % through the sticky's 2.5 s fuse and is back at 100 % before the kill at 4830.
```
follow  @0 0 eye -1500,-4000,1800 at 1000,8000,800 fov 70
speed   @2600 200 ramp 200
speed   @4400 100 ramp 200
```

`s1c.track.ubd`: a fixed eye 26 m along the deck and 4 m to its left, 3 m up, looking back at the three suits. They face the camera as they place.
```
pose    @0 eye -110215,-89482,103000 at -115055,-103214,100500 fov 70
```

`s1d_tp.track.ubd`: a fixed eye 34 m north of the flag's landing and 30 m over the ground, looking south up the slope at the upper door. The flag comes out of the door, arcs down the slope toward the camera and lands in the lower part of the frame.
```
pose    @0 eye -185000,-92000,145000 at -183000,-137000,123000 fov 70
```
The geometry (the track's `fov` is vertical, `render/camera3d.hpp` `vertical_fov`; at 1536 × 1080 the horizontal half-angle is 44.9°):
- the view points at azimuth −87.5°, pitch −26.0°;
- the door (−177282, −158306, about 141500), 66.8 m away, is 4.1° right of centre and 22.8° above it, at about y 216 of 1080;
- the landing (−188190, −125507, 106810), 33.7 m away, is 7.9° left of centre and 22.8° below it, at about y 864.

The camera stands north because round 1's 20 m surface grid (`probes/learn08-stage-1/output.txt`, G rows) has the ground rising to 129–147 m at x −220…−240 m, west of the landing, so a camera beside the arc on that side would stand in the hill.
- Along the sight line to the landing, the grid's ground stays under the line: 111 m at y −100 against a line at 135.8 m, and about 111.7 m at y −120 against 113.3 m.
- The grid is coarse, hence the fallback below.

`s1b_tp`'s geometry (the eye sits relative to the feet and turns with the view yaw, `render/look_at.hpp` `bodyFramePoint`):
- the view points 11.8° right of the Clear's facing, pitched 4.6° down;
- the Clear is about 8.8° right of centre (x about 887), spanning y 483–776;
- the +axis lower door, about 16 m ahead, spans y 194–452.

### Captures

All use config dir `generated/advent/08/config`, size 1536x1080:

| name | scene | track | from–to (recording ms) | HUD | expected raw |
|---|---|---|---|---|---|
| `c1a_pov` | `s1a` | `pov` | 300–3800 | `keys` | about 3500 ms |
| `c1a_tp` | `s1a` | `s1a_tp` | 300–3800 | `keys` | about 3500 ms |
| `c1a_in` | `s1a` | `s1a_in` | 0–3800 | `no` | about 3800 ms |
| `c1b_pov` | `s1b` | `pov` | 0–2900 | `keys` | about 2900 ms |
| `c1b_tp` | `s1b` | `s1b_tp` | 1500–5400 | `keys` | about 2970 ms |
| `c1c` | `s1c` | `s1c` | 0–2600 | `no` | about 2600 ms |
| `c1d_pov` | `s1d` | `pov` | 0–2500 | `keys` | about 2500 ms |
| `c1d_tp` | `s1d` | `s1d_tp` | 0–4500 | `no` | about 4500 ms |

**`c1b_tp`'s raw length:** 1100 + 133 + 800 + 133 + 800. The kill (recording 4830) falls at raw about 2400.

The coder records the ffprobe values in `SCENES.md`.

### F badge box

L-08-asm frames the arm key's F badge with a `boxes` entry (L-08-compose), measured on a still, as the runway fixes.
- The coder extracts `c1a_pov` at raw 2350 (recording 2650, the arm key held). It writes the pixel rectangle `x,y,w,h` of the lit F badge in the `weapons` element's arm row, in the 1536 × 1080 frame, into `SCENES.md`.
- It does the same at raw 2000 of `c1b_pov` (the 2 s hold) and records both. They must be equal: the HUD layout does not move.
- The first review round measured 1324,1038,22,20 in both stills (the badge's core 1325,1039,20,18). A reshoot that changes no HUD config keeps that value.

### `throw.sh`

- `set -euo pipefail`; a header comment in the style of `07/wall.sh`;
- `source tools/capture/advent/08/scene_lib.sh`, then `scene08_setup throw`;
- the four runs, then all fifteen checks, then the captures in table order;
- with `THROW_CHECKS_ONLY=1` it stops after the checks, as `wall.sh` does with `WALL_CHECKS_ONLY`.

### Blast radius

- No Bazel target and no C++ or Python code changes.
- Nine files, all in `tools/capture/advent/08/`: `scene_lib.sh`, `throw.sh`, six tracks and `SCENES.md`. About 40–50 coder turns.

### Derived data

None in the tree. The checks pin today's kernel and map: a combat, arm or map change stops `throw.sh` with its `expected` line.

## Acceptance criteria

- The nine files exist; the tracks hold the plan's key lines.
- `scene_lib.sh` defines `scene08_setup`, `scene08_run`, `scene08_expect_trace` and `scene08_capture`, and honours `scene08_map`.
- `throw.sh` runs the four scenes with the plan's commands, checks all fifteen lines before the first capture, and makes the eight captures. `THROW_CHECKS_ONLY=1` stops after the checks with exit 0.
- `SCENES.md` holds, for point 1:
  - the time rule;
  - the scene commands in words and the checks;
  - the captures with their measured raw lengths and `c1b_tp`'s speed spans;
  - the F badge rectangle(s);
  - the stills below with what each shows.
- Stills, extracted with `ffmpeg -ss` from the coder's captures:
  - `c1a_pov` at raw 400: the launcher in hand, the lower door ahead;
  - `c1a_pov` at raw 2350: the F badge lit, FIRE not lit;
  - `c1a_pov` at raw 2950: the sticky in flight, entering from the right of the view, while the launcher stays in hand;
  - `c1a_tp` at raw 2950: the Clear with the launcher in hand and the throwing arm forward;
  - `c1a_in` at raw 1740: a burst at the stand with the heavy on it;
  - `c1a_in` at raw 3750: the heavy stopped nearer the camera, the stand empty (at raw 3500 the fourth burst's dome still covers it);
  - `c1b_pov` at raw 1200: the F badge lit;
  - `c1b_tp` at raw 1000: the Clear right of centre with head and shoulders above the key caps and right of the vitals panel, and the +axis lower door in frame;
  - `c1b_tp` at raw 2450: the blast in the +axis lower door;
  - `c1d_tp` at raw 200: the upper door in the upper part of the frame and the slope below it;
  - `c1c` at raw 2400: three suits and three placed deployables on the deck;
  - `c1d_pov` at raw 900: the flag leaving the view, the door opening ahead;
  - `c1d_tp` at raw 2000: the flag in the air between the door and the camera;
  - `c1d_tp` at raw 4400: the flag lying on the slope in the lower part of the frame.

  In every third-person still the named suit is in frame and not hidden by the key caps.
- **Framing fallback** (no question needed):
  - When `c1a_tp` shows the Clear under the key caps, lower its look point's `up` from 1500 to 500. When `c1b_tp` does, lower its look point's `up` from 800 to 0. A lower look point tilts the view down and lifts the suit in the frame.
  - When `c1d_tp`'s landing is hidden behind the slope, change the eye z to 155000 and the look point z to 128000. The landing then sits 24° below centre and the door 19.6° above it.
  - When `c1a_in` shows the camera outside the tunnel, move its eye to 10 m along the axis: (−177107, −158404, 122300).
  - Each change is recorded in `SCENES.md`; no other number changes.
- No file outside `tools/capture/advent/08/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-77 (video 08, point 1 footage):
1. With a display, run `tools/capture/advent/08/throw.sh` from the repo root. It ends without an error line.
2. Open `generated/advent/08/c1a_pov.mp4`, `c1a_tp.mp4` and `c1a_in.mp4`.
   - Correct: four launcher shots go into the lower door. Inside, they burst at the stand, and the heavy backs out of the blasts. Then the F badge lights briefly and a sticky grenade leaves from the arm about half a second later, while the launcher stays in hand.
   - Wrong: the launcher is put away for the throw; the grenade leaves at the press.
3. Open `c1b_pov.mp4` and `c1b_tp.mp4`.
   - Correct: the F badge stays lit for 2 s, the throw leaves the moment the key is let go, and the blast kills the heavy in the doorway.
4. Open `c1c.mp4`.
   - Correct: one after the other, the light drops a mine, the medium a marker and the heavy a protector on the deck in front of them.
5. Open `c1d_pov.mp4` and `c1d_tp.mp4`.
   - Correct: the light throws the flag out of the upper door, and it arcs down the slope and lands.

## Sequencing

1. `scene_lib.sh`.
2. The six tracks.
3. `throw.sh` with the four runs and fifteen checks. Run it with `THROW_CHECKS_ONLY=1`: the checks pass.
4. `throw.sh` captures. Run it, view the stills, apply the fallback if needed, and measure the F badge.
5. `SCENES.md`.

The tree stays green after every step (no target). L-08-flag, L-08-weapon and L-08-grapple source `scene_lib.sh` and start after this plan merges.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; `scene_lib.sh` functions documented as in 07.
- [x] Every number has a source (probe `learn08-throw-1`, the runway's rounds 1–9), and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code or probe output read for this plan.
- [x] Manoeuvre premises carry probe results with passed sanity lines.
- [x] Playtest steps hold only what a human must see, in absolute terms; P-REP-77 is free.
- [x] Scene, track and capture times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No dependency edge; no target.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: not touched.
- [x] Acceptance criteria cover every "In" scope line.
- [x] Open questions empty.
