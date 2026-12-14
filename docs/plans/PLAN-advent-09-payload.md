# PLAN-advent-09-payload: video 09 point 2 (choose your payload), scenes 2a–2d

Status: ready
Pair: normal
Backlog source: `docs/backlog/advent-laerning-throwables.md` (payload: explosive, impulse, shock "... and rubber"; the capper scene and the rubber scene), refined in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 09: throwables", point 2 rows; piece L-09-payload)
Concept sources: `guidance/unbound - weapons - public summary.csv`, "grenade slot weapons" / "payload":
- "(default)": "does damage";
- "(kinetic)": "half damage, same knockback; can force flagdrop on direct hit";
- "(shock)": "overcharge enemy (see melee); can force flagdrop on direct hit (drop without extra impuls)";
- "(rubber)": "makes one patch of the environment bouncy (100% return of kinetic energy) for short time".

The game's payload tokens are `explosive`, `impulse`, `shock` and `rubber` for these rows. No deviation or under-playtest file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Footage for point 2 of the throwables lesson: the four payloads, each in one short clip.
- **2a–2c:** a CORE light capper with no shield jets in from the hill through DEEP's v+ doorway and skis toward the flag. The DEEP heavy "HoF" stands in the stand's centre beside the flag and throws an impact grenade at it. Only the payload changes:
  - explosive kills the capper in the corridor;
  - impulse shoves it on past the flag, out of reach, and out of the far doorway;
  - shock overcharges it: it skis through the flag without grabbing it.
- **2d:** the CORE medium "Clear" throws a rubber impact grenade onto the hilltop, jets straight up, comes down on the patch, and the bounce throws it through the doorway into the stand.

## Scope

- In, all under `tools/capture/advent/09/`:
  - `payload.sh`: four scenes, their twelve checks and eight captures;
  - three tracks: `s2_in.track.ubd`, `s2d_tp.track.ubd` and `s2d_pov.track.ubd`;
  - the point-2 sections of `SCENES.md`.
- Out:
  - `scene_lib.sh` and `pov.track.ubd`, which L-09-chassis writes; this plan sources and uses them;
  - points 1 and 3 (L-09-chassis, L-09-deploy);
  - `lesson.json` and the info texts (L-09-asm);
  - any game, map, HUD or tool change.

## Current state

- **Depends on L-09-chassis** (`PLAN-advent-09-chassis.md`), which adds:
  - `tools/capture/advent/09/scene_lib.sh`: `scene09_setup`, `scene09_run` (`--map "${scene09_map:-dangerous_crossing_t2}" --viewer 0`), `scene09_expect_trace` (`grep -qxF`) and `scene09_capture NAME SCENE TRACK FROM TO HUD SIZE CONFIG`, as in 08;
  - `tools/capture/advent/09/pov.track.ubd` (`pov @0 0`).
  
  This plan starts after that one merges.
- **Map** `dangerous_crossing_t2`, the DEEP (team 2) stand. The chassis plan's "Current state" describes it; this plan uses the same local frame for orientation only:
  - origin (129175, 217192);
  - u along world (0.5, 0.8660), v along (−0.8660, 0.5);
  - `at(u, v) = (129175 + 0.5u − 0.866v, 217192 + 0.866u + 0.5v)`.
  
  Features in that frame:
  - the platform floor is at z 110772, and the team-2 flag stands at (0, 0);
  - the open centre is |u|, |v| ≤ 4 m, under the roof at z 128.8 m;
  - the v+ doorway is at |u| ≤ 4 m, z 110.8–118.8 m, and leads into a corridor at 4 ≤ v ≤ 14 m under a deck slab (underside z 118.77 m);
  - outside it a hill rises to the platform's height, with ground z about 112.6 m at v 35.7 m and 114.4 m at local (2, 40).
- **Time rule:** as in `08/SCENES.md` and the chassis plan:
  - `--do` times are scene ms;
  - in `ctf` the trace block for scene time P carries `tick` (P + 3010) ms;
  - captures and track keys take recording ms = scene ms − 10.
- **Rules the scenes show** (from code):
  - Shock: overcharge with no grab or return for 1 s (`unbound/game/shock.hpp`).
  - A rubber patch lives 5 s (`k_rubber_patch_lifetime_ns`, `unbound/game/rubber_patch.hpp`) and has a 2 m radius (`unbound/common/weapon/explosion.hpp`, row `k_grenade_impact_rubber`). A body that hits it at 1 m/s or more into the face is mirrored with its speed kept (`physics/rubber_patch.hpp` `rubberBounce`).
- **Capper armour (developer decision):** on a light, the shock deals at least as much as the explosive (140 against 100 here), so no single armour lets the explosive kill and the shock spare.
  - 2a's capper starts at 20 % armour, 2b's and 2c's at 40 %.
  - The landing and the throw are identical in all three.
- **Measurements** (BASE `35139f2`; runway "Stage measurements (L-09-stage)"):
  - `learn09-payload-1` … `-7` chose the set-up:
    - press 2880 at pitch −6: explosive at 20 % kills for presses 2800–2920, impulse at 40 % passes for 2800–2880, shock at 40 % for 2860–2960;
    - the rubber run from local (2, 40) with jet 1100: jets 1200 and 1300 and five other aim cells also qualify.
  - `learn09-payload-8` (`probes/learn09-payload-8/output.txt`) ran the exact commands below and is the source of every check line. Its sanity row passed: the chassis scene s1a's burst at 1580 at (123384, 225074, 113290).

## Design

### Measured scene results (`learn09-payload-8`)

Times are scene ms.
- **2a–2c, the shared part:**
  - the capper leaves the hill at 1000;
  - it flies in through the v+ doorway at about 3100 and lands in the corridor at 3280 (v 11.7);
  - the HoF's tap at 2880 launches the grenade at 3440;
  - the grenade bursts on the corridor floor at 3750 at (120444, 222149, 110842), local (−0.1, 10.0), 4.2 m behind the capper, which is then at local (−1.6, 5.8).
- **2a (explosive, armour 20 %):** 100 damage; the capper dies at 3750.
- **2b (impulse, 40 %):**
  - 61 damage, which leaves armour 139;
  - the push takes the capper from 12.7 to 22 m/s along its run;
  - it passes 1.6 m from the flag at about 4000 without grabbing it, leaves through the v− doorway at about 4500 and lands on the ground 50 m beyond at 6460, taking 15 fall damage and staying alive.
- **2c (shock, 40 %):**
  - 140 damage, which leaves armour 60, and the capper is overcharged;
  - it skis on at 15 m/s and passes 1.27 m from the flag at about 4100 without grabbing it;
  - it leaves through the v− doorway and lands below at 6930, taking 21 fall damage and staying alive.
- **2d (rubber):**
  - the tap at 300 launches at 860; the patch bursts at 1020 at (98798, 233598, 111947), local (−1.0, 34.5);
  - the Clear jumps at 1300 and jets up to z 127.3 m at 3400;
  - it falls onto the patch at 5160 at 17.3 m/s and leaves at 17.4 m/s, 22° up;
  - it crosses the doorway at 6460 at u −1.9, z 112224 (1.45 m over the floor), lands in the corridor at 6700 and stands at local (−2.3, 7.5).

### Scenes (`payload.sh`)

Each scene runs through `scene09_run <name> --mode ctf <args>`, with the `--do` order exactly as written.

**`s2a`**, **`s2b`** and **`s2c`**. `P` / `A` are `explosive` / 20, `impulse` / 40 and `shock` / 40:
- the HoF (ego) stands at local (−3, −3), looking down the v+ corridor;
- the capper starts on the hill at local (0, 44).
```
--suit heavy --ego-team 2 --grenade impact:P --spawn-xy 130273,213094,110772 --until 7000
--do look:137.0,-6@0 --do throw_hold:150@2880
--agent suit=light,team=1,x=91070,y=239192,yaw=-30,armor=A,shield=0,name=capper
--do 1:look:-30,0@0 --do 1:jump@1000 --do 1:jet:700@1000 --do 1:thrust_z:u:350@1000
--do 1:move:f:3000@1000 --do 1:ski:4000@1700
```

**`s2d`** (the Clear, ego, at local (2, 40), with loadout 8's weapons):
```
--suit medium --ego-team 1 --grenade impact:rubber --weapons sword,pistol,disc_launcher_s,grenade_launcher_m --slot 3
--spawn-xy 95534,238924 --until 7500
--do look:-58,-34@0 --do throw_hold:150@300 --do look:-30,0@1100
--do jump@1300 --do jet:1100@1300 --do thrust_z:u:1100@1300
```

### Checks

These are whole trace lines (`scene09_expect_trace`), each from the probe's output for exactly these commands. If one fails, the coder stops and reports it rather than re-pinning.

| scene | line |
|---|---|
| `s2a` | `event fire 0 0 grenade` |
| `s2a` | `event explosion 0 0 grenade 120444 222149 110842` |
| `s2a` | `event damage 0 1 100 explosion` |
| `s2a` | `event death 0 1` |
| `s2b` | `event damage 0 1 61 explosion` |
| `s2b` | `event damage 1 1 15 environment` |
| `s2b` | `agent 1 1 173303 192238 95360 14512 -13370 295 124 0 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0` |
| `s2c` | `event damage 0 1 140 explosion` |
| `s2c` | `event damage 1 1 21 environment` |
| `s2c` | `agent 1 1 163848 197574 94645 7965 -10008 795 39 0 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0` |
| `s2d` | `event explosion 0 0 grenade 98798 233598 111947` |
| `s2d` | `agent 0 1 121488 218940 110772 0 0 19 1500 500 2000 3 grenade_launcher_m 3 grenade 0 0 0 0 0 0 0` |

What the lines show:
- `s2b` and `s2c`: the `agent 1` line is the capper alive and below the stand, 40–50 m past it, holding its grenade rather than the flag (an agent carrying the flag shows `1 flag` there).
- `s2d`: the `agent 0` line is the Clear standing inside the corridor.
- A grep cannot pin an absence. `SCENES.md` records from the probe, unchecked: that no flag is grabbed in 2b and 2c, and the flag distances.

### Tracks (`tools/capture/advent/09/`)

Each track starts with a comment saying what it shows, in the style of 08's. All times are recording ms. The first-person captures of 2a–2c use the chassis plan's `pov.track.ubd`.

**`s2_in.track.ubd`**: inside the stand's open centre, at local (3.5, −3.5), 6.2 m over the floor, looking into the v+ corridor. It serves 2a, 2b and 2c.
```
pose    @0 eye 133956,218473,117000 at 124095,218393,111500 fov 70
```
What it frames (local azimuths from the eye; the view points at 120.5° and pitches 29° down):
- the doorway at (0, 14): 19° right of centre, 10° above it;
- the burst at (−0.1, 10.0): 16° right;
- the flag at (0, 0): 15° left;
- the capper at the flag: 23° left, 10° below centre;
- the HoF at (−3, −3): 55° left, outside the frame.

The capper comes down the corridor toward the camera and leaves the frame on the left after the flag.

**`s2d_tp.track.ubd`**: a fixed eye above the hill behind the Clear, at local (12, 54), z 132 m, looking down the slope at local (−1, 26), z 117 m.
```
pose    @0 eye 88410,254584,132000 at 106158,229326,117000 fov 70
speed   @1500 200 ramp 200
speed   @4700 100 ramp 200
```
The view points at local azimuth −114.9° and pitches 25.9° down. Angles from the centre of the frame:

| point | horizontal | vertical |
|---|---|---|
| Clear's start (2, 40, 114.4) | 10.6° | 19.8° below |
| apex (2, 40, 127.3) | 10.6° | 10.6° above |
| patch (−1, 34.5, 111.9) | 8.8° | 14.8° below |
| doorway sill (0, 14, 110.8) | 8.2° to the other side | 1° below |

Line of sight to the doorway: at v 36 the line is at z 122.5 m over ground at 112.6 m, and at v 32 it is at 120.3 m over 109.7 m.

**`s2d_pov.track.ubd`**: the Clear's first person, with the same speed span as `s2d_tp`.
```
pov     @0 0
speed   @1500 200 ramp 200
speed   @4700 100 ramp 200
```

The speed span plays the rise and the fall at double speed (recording 1500–4900) and is back at 100 % before the bounce (recording 5150).

### Captures

All captures use config dir `generated/advent/09/config` and size 1536x1080.

| name | scene | track | from–to (recording ms) | HUD | expected raw |
|---|---|---|---|---|---|
| `c2a_pov` | `s2a` | `pov` | 2300–4300 | `keys` | about 2000 ms |
| `c2a_in` | `s2a` | `s2_in` | 2800–4500 | `no` | about 1700 ms |
| `c2b_pov` | `s2b` | `pov` | 2300–4300 | `keys` | about 2000 ms |
| `c2b_in` | `s2b` | `s2_in` | 2800–4500 | `no` | about 1700 ms |
| `c2c_pov` | `s2c` | `pov` | 2300–4300 | `keys` | about 2000 ms |
| `c2c_in` | `s2c` | `s2_in` | 2800–4500 | `no` | about 1700 ms |
| `c2d_pov` | `s2d` | `s2d_pov` | 0–7000 | `keys` | about 5370 ms |
| `c2d_tp` | `s2d` | `s2d_tp` | 0–7000 | `no` | about 5370 ms |

- **Raw length of the 2d captures:** 1500 + 133 + 1500 + 133 + 2100. The bounce (recording 5150) falls at raw about 3520, and the doorway crossing (recording 6450) at about 4820.
- **2a–2c alignment:** the burst (recording 3740) falls at raw 1440 in the `pov` captures and at raw 940 in the `in` captures.

The coder records the ffprobe values in `SCENES.md`.

### `payload.sh`

- `set -euo pipefail`, and a header comment in the style of `08/throw.sh`;
- `source tools/capture/advent/09/scene_lib.sh`, then `scene09_setup payload`;
- the four runs, then all twelve checks, then the captures in table order;
- with `PAYLOAD_CHECKS_ONLY=1` it stops after the checks with exit 0.

### Blast radius

- No Bazel target and no C++ or Python change.
- Five files, all in `tools/capture/advent/09/`:
  - new: `payload.sh` and the three tracks;
  - edited: `SCENES.md`, which gains its point-2 sections.
- About 30–40 coder turns.

### Derived data

None in the tree. The checks pin today's kernel and map. A combat, payload, rubber, flag or map change stops `payload.sh` with its `expected` line.

## Acceptance criteria

- `payload.sh` and the three tracks exist, and the tracks hold the plan's key lines.
- `payload.sh` runs the four scenes with the plan's commands, checks all twelve lines before the first capture, and makes the eight captures. `PAYLOAD_CHECKS_ONLY=1 tools/capture/advent/09/payload.sh` stops after the checks with exit 0.
- `SCENES.md` holds, for point 2:
  - the scene commands in words, and the checks;
  - the measured results above, including the unchecked ones (no grab in 2b and 2c, the flag distances);
  - the developer's armour decision;
  - the captures with their measured raw lengths and the speed spans;
  - the stills below, with what each shows.
- Stills, extracted with `ffmpeg -ss` from the coder's captures:
  - `c2a_pov` at raw 400: the capper in the air or landing in the corridor ahead, and the F badge not lit;
  - `c2a_pov` at raw 640: the F badge lit (the tap holds the key from raw 570 to 720);
  - `c2a_pov` at raw 1440: the burst in the corridor;
  - `c2a_in` at raw 300: the capper in the doorway or the corridor;
  - `c2a_in` at raw 1100: the capper down in the corridor, no capper near the flag;
  - `c2b_in` at raw 1200: the capper at the flag or just past it, at the left of the frame;
  - `c2c_in` at raw 1300: the capper at the flag, with the flag still on its stand;
  - `c2d_tp` at raw 1200: the Clear on the hill, still on the ground, with the rubber patch (burst at raw 1010) on the slope ahead of it;
  - `c2d_tp` at raw 3520: the Clear at the patch, low in the frame;
  - `c2d_tp` at raw 4600: the Clear in the air between the patch and the doorway;
  - `c2d_pov` at raw 4700: the doorway filling the centre of the view.
  
  Every third-person still shows the named suit in the frame.
- **Framing fallback** (no question needed):
  - When `s2_in`'s eye is inside geometry, or the doorway is out of frame, move the eye to local (3, −3), z 116 m (`eye 133273,218290,116000`).
  - When `s2d_tp` shows ground across the doorway, raise the eye to z 140000.
  - Each change is recorded in `SCENES.md`; no other number changes.
- No file outside `tools/capture/advent/09/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: there is no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-90 (video 09, point 2 footage):
1. With a display, run `tools/capture/advent/09/payload.sh` from the repo root. It ends without an error line.
2. Open `generated/advent/09/c2a_in.mp4`, `c2b_in.mp4` and `c2c_in.mp4` in turn.
   - Correct: three times the same light flies in through the doorway and skis toward the flag, and a grenade bursts behind it. Then:
     - in `c2a` it dies in the corridor;
     - in `c2b` it is shot forward, past the flag, faster than it came;
     - in `c2c` it slides through the flag, and the flag stays on its stand.
   - Wrong: the light picks up the flag, or the three runs differ before the burst.
3. Open `c2d_tp.mp4` and `c2d_pov.mp4`.
   - Correct: the medium throws a grenade onto the slope ahead, rises straight up and falls back onto that spot, and is thrown off it through the doorway into the stand.
   - Wrong: the bounce goes elsewhere than toward the doorway, or the medium jets after the bounce.

No existing step is superseded.

## Sequencing

1. The three tracks.
2. `payload.sh` with the four runs and twelve checks. Run it with `PAYLOAD_CHECKS_ONLY=1`; the checks pass.
3. The `payload.sh` captures. Run the script, view the stills, and apply the fallback if needed.
4. The point-2 sections of `SCENES.md`.

The tree stays green after every step (there is no target).

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; the plan uses `scene_lib.sh` from L-09-chassis as specified there.
- [x] Every number has a source: probes `learn09-payload-1` … `-8` and the runway's rounds. Every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code, manifest or probe output read for this plan.
- [x] Every manoeuvre premise carries a probe result with a passed sanity line.
- [x] The playtest steps hold only what a human must see, in absolute terms; P-REP-90 is free.
- [x] Scene, track and capture times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No dependency edge; no target.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: not touched.
- [x] Acceptance criteria cover every "In" scope line.
- [x] Open questions empty.
