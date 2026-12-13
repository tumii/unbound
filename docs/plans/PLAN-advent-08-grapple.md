# PLAN-advent-08-grapple: video 08 point 4 (grapple arm) and the design note's clips

Status: ready
Pair: low
Backlog source: `docs/backlog/advent-learning-arm-slot.md` ("grapple" scene, "design notes ... left: tutorial map leg b ..., leg d ..."), refined in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 08: arm slot", rows "4 grapple arm" and "note 1"; piece L-08-grapple)
Concept sources:
- `guidance/unbound - weapons - public summary.csv` row "grappling hook": "as many shots as grenade slots, only clamps to 'hard' materials (this includes players and flags), cord can be cut by damage";
- `guidance/unbound - gunplay.csv` row "the arm slot": "your armor is equipped with a multi-function arm, usually used to toss grenades";
- `guidance/under-playtest-grapple-shot-count.md` (3/4/5 shots, the pouch count): the scene uses one cast, so the count does not matter.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

This plan delivers footage for two parts of video 08:
- **Point 4**: the panel text is "arm key: wind up, fire on release", "visual guidance" and "tap to sever".
- **The design note's two bottom clips**: tutorial leg B (an impulse jump that clears B's catch tube) and leg D (the rubber-grenade bounce).

In point 4, a light stands on `ubd_tutorial` pillar D and holds the arm key aimed 4° beside the leg-E orb, so the aim help shows the red X. It turns onto the orb, where the aim help shows the orb, and releases. The hook attaches and the light swings north. A second tap cuts the rope at the swing's peak, and the light lands on the East roof.

## Scope

- In:
  - `tools/capture/advent/08/grapple.sh`: scenes `s4` and `s4_miss`, their checks, and the captures `c4_pov` and `c4_tp`;
  - `tools/capture/advent/08/notes.sh`: scenes `sn_b` and `sn_d`, their checks, and the captures `cn_b` and `cn_d`;
  - four new tracks in `tools/capture/advent/08/`: `s4_pov`, `s4_tp`, `sn_b` and `sn_d` (`.track.ubd`);
  - a new section "Point 4 and the design note" in `tools/capture/advent/08/SCENES.md`.
- Out:
  - the coda clips: the grapple onto the flying flag and the tow. They are `PLAN-advent-08-coda` (piece L-08-coda), which comes with a real swoop by the developer's decision;
  - `lesson.json`, the boxes and the design card text (L-08-asm);
  - any C++ change, including the probe-only `grapple` trace line;
  - any edit to `scene_lib.sh`, `throw.sh`, `flag.sh` or `weapon.sh`.

## Current state

- **`08/scene_lib.sh`**:
  - `scene08_run` uses `${scene08_map:-dangerous_crossing_t1}`, so a script sets `scene08_map=ubd_tutorial` before its runs;
  - `scene08_expect_trace NAME LINE` is a `grep -qxF`;
  - `scene08_capture NAME SCENE TRACK FROM TO HUD SIZE CONFIG`.

  `weapon.sh` is the model to follow: checks before captures, `WEAPON_CHECKS_ONLY=1`, the same header comment style.
- **Mode and time:** `scene_replay`'s default mode is `ctf` (`tools/scene_replay/scene_replay_args.hpp:30`). These scenes pass `--mode ctf` explicitly, which is the mode the probes ran.
  - The time rule of `08/SCENES.md` holds: trace `tick` = scene ms + 3010, and recording ms = scene ms − 10.
  - All times below are scene ms unless they are marked "rec" or "raw".
- **Grapple:** the arm key charges, and its release casts once the 0.5 s spin-up is reached (`docs/KEYS.md`; runway "Grapple arm").
  - A second tap releases the rope: it goes from attached to idle on the next tick (probe `learn08-grapple-2`).
  - While the key charges, the aim help draws the predicted flight. It ends in an orb when the hook would attach, and is half-translucent with a red X when it would not (`src/unbound/app/preview_overlays.hpp`, `buildPreviewOverlays`, "grapple_aim"; `src/unbound/preview/grapple_aim.hpp` `previewGrappleAim`, which returns nothing unless `arm.charge_ns > 0`).
  - `charge_ns` is replay state (`src/unbound/sync/serialization.cpp:689`), and the preview draws when `ego_in_world` holds. The 3b capture drew the laser beam under the same gate in a replay pov (`08/SCENES.md` stills, `c3b_pov` 900). Whether the grapple aim help draws in a replay capture has not been seen yet. The stills below check it.
- **No grapple trace line** exists in `appendTrace` (`tools/scene_viewer/scene_runner.cpp`). The checks therefore pin agent lines and explosion events only.
- **Tutorial landmarks** (`maps/ubd_tutorial_source/gen_tutorial.py`; runway rounds 23–26):
  - pillar tops are at feet z 36000: A at (158000, 70000), B at (40000, 70000), D at (158000, −70000), and C's east edge at (48000, −70000);
  - the East roof spans x 70–156.5 m, |y| ≤ 15 m, at z 36 m;
  - the leg-E orb is hooked at anchor (153507, −42733, 67500);
  - B's catch tube top is at z 70 m;
  - rubber pad 1 is at (79000, −70000, 2150).
- **Track grammar** (`src/unbound/shell/camera_track.hpp`): `pose`, `follow <id> eye <r,f,u> at <r,f,u>` (the agent's view yaw frame; the eye is clipped against the map), `pov`, and `speed @<ms> <percent> [ramp <ms>]`. Times are multiples of 10.
  - Track fov is horizontal (`render/fov.hpp`).
  - At 1536x1080 the half-angles are 35° horizontal and 26.2° vertical; at 1920x1080 they are 35° and 21.5°.
- **Design-card clips** are fitted into 956 × 536 (`tools/capture/advent/LESSON.md`, "Design card"), so the note clips are captured at 1920x1080 and lose nothing to bars.
- **Known issues the footage meets:**
  - 26-11-30-12 (the X is always red, and the first-person aim line enters from the top right);
  - 26-12-06-12 (a flying hook is drawn at whole-tick positions);
  - 26-12-01-12 (pillar seam sparkle).

  None blocks a scene, and the stills note them where seen.

## Design

### Measured results

The measurements come from probes `learn08-grapple-1` and `-2`, BASE `199cf33`, output in `probes/learn08-grapple-{1,2}/output.txt`. Both used `scene_replay --mode ctf` (the default) on `ubd_tutorial` with the exact arguments below.

Sanity rows passed. The runway's rounds 24–26 measured with `scene_trace`, without the pre-roll, and reproduce shifted by 3010 ms:
- leg E: attach at 1210, rope off one tick after the 3600 tap, end (147429, −5246, 36000);
- leg B: lift-off 380, burst at 630 2.07 m below the feet, apex 126081 mm at 5180, armour full;
- leg D: burst at 1650 at (81604, −69218, 2220), bounce at 3900 (vz −20195 → +20070 mm/s), end (160915, −70000, 36000), armour full.

**Point 4 (`s4`)**, on pillar D:
- the cast leaves at 2010 and attaches to the orb at 2520;
- the swing peaks at 4860 at z 48969;
- the tap at 4900 sets the rope idle at 4910;
- the light lands on the roof at 6490 at (148188, −9984, 36000) and walks to rest at (147429, −5246, 36000).

Margins:
- every tap from 4300 to 5100 gives the identical landing and end; 4100 and 5300 also land on the roof;
- without the tap the rope stays attached to the end and the light never lands (ends at (156675, −62458, 40587)), so the tap is what lets go.

**Beside the orb:** every yaw offset of ±4, ±6, ±8 and ±10° at pitch 49.46 casts and misses (no attach; the hook flies and retracts). The on-orb cast attaches. The plan takes +4°, the smallest offset, with +6° also missing. The light stays standing on D after the missed cast.

**Leg B (`sn_b`):**
- the grenade bursts at (157728, 70133, 36070);
- the apex is 126.1 m at 5180;
- the light stays above z 102.1 m within 8 m of B's axis, at least 32 m above the tube top;
- it is 118 m short of B at 3000 and passes over B at about 7400.

**Leg D (`sn_d`):**
- the grenade bursts on pad 1 at 1650;
- the light bounces on the pad at 3900 and peaks at 38.3 m at 6660;
- it rests on pillar D from 10510.

### Scenes

`grapple.sh`, after `scene08_setup grapple` and `scene08_map=ubd_tutorial`:

```sh
scene08_run s4 --mode ctf --suit light --arm-item grapple --spawn-xy 158000,-70000 --until 8000 \
    --do look:102.28,49.46@0 --do throw_hold:1800@200 --do look:98.28,49.46@1100 \
    --do move:f:3000@2800 --do throw_hold:150@4900

scene08_run s4_miss --mode ctf --suit light --arm-item grapple --spawn-xy 158000,-70000 --until 3000 \
    --do look:102.28,49.46@0 --do throw_hold:150@200
```

`notes.sh`, after `scene08_setup notes` and `scene08_map=ubd_tutorial`:

```sh
scene08_run sn_b --mode ctf --suit light --arm-item grenade --grenade impact:impulse \
    --spawn-xy 158000,70000 --until 9000 \
    --do look:180,-89@0 --do throw_hold:150@0 --do jump@350 --do jet:6000@350 \
    --do thrust_z:u:3000@350 --do move:f:6000@700 --do look:180,0@700

scene08_run sn_d --mode ctf --suit light --arm-item grenade --grenade impact:rubber \
    --spawn-xy 48000,-70000 --until 11000 \
    --do look:0,-41.0@0 --do throw_hold:150@0 --do look:0,0@700 --do jump@700 \
    --do move:f:5000@700 --do jet:400@700 --do jet:1200@3500 --do thrust_z:u:1200@3500
```

- `s4_miss` is a check scene only: it shows that the aim `s4` holds from 200 to 1100 would not attach. Its cast uses the same pose at the same spot, so the aim help's X in `s4` is that miss (`previewGrappleAim` runs the cast's own flight).
- Leg D's second jet must stay exactly `jet:1200@3500`: 900 ms falls short and 1800 overshoots (runway round 25).
- `sn_d`'s `--until 11000` covers the rest at 10510. The probe ran 12000, and the end line is the same at rest.

### Checks

Exact lines (`scene08_expect_trace`):

| scene | line |
|---|---|
| `s4` | `agent 0 1 147429 -5246 36000 0 0 39 496 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` |
| `sn_b` | `event explosion 0 0 grenade 157728 70133 36070` |
| `sn_b` | `agent 0 1 80687 63950 122829 -28135 -1148 -7850 500 375 160 2 disc_launcher_s 2 grenade 0 0 0 0 0 0 0` |
| `sn_d` | `event explosion 0 0 grenade 81604 -69218 2220` |
| `sn_d` | `agent 0 1 160915 -70000 36000 0 0 13 500 500 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0` |

- `s4`'s line is the rest on the roof. It appears only when the rope was cut and the light landed.
- `sn_b`'s second line is the light at 5990, 80.7 m out at z 122.8 m, on its way over B.
- `sn_d`'s second line is the rest on pillar D.

A last-line check for `s4_miss`: the last `agent 0 ` line of `generated/advent/08/s4_miss.trace` must be exactly `agent 0 1 158000 -70000 36000 0 0 0 500 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0`. That means one shot spent and the light still standing on D's centre; a hooked cast moves it (the on-orb contrast ends at (154319, −47636, 47586)).
- Implement it as `[[ "$(grep '^agent 0 ' "$scene08_out/s4_miss.trace" | tail -n 1)" == "<line>" ]]`.
- On failure it prints `grapple: scene s4_miss: last line is not '<line>'` to stderr and exits 1.
- A plain `grep -x` is not enough, because a hooked cast passes through the same line before the pull.

Each script ends its checks with `echo "grapple: all checks pass"` / `echo "notes: all checks pass"`, then stops if `GRAPPLE_CHECKS_ONLY=1` / `NOTES_CHECKS_ONLY=1`.

### Tracks (`tools/capture/advent/08/`)

Each file starts with a `#` comment line saying what the shot shows, in the style of `s3a.track.ubd`.

`s4_pov.track.ubd`: first person, double speed during the walk into the swing:
```
pov     @0 0
speed   @2600 200 ramp 100
speed   @4500 100 ramp 100
```

`s4_tp.track.ubd`: a fixed eye 61 m east of the swing at 50 m height, looking west at its middle, with the same speed keys:
```
pose    @0 eye 213000,-40000,50000 at 152000,-38000,45000 fov 70
speed   @2600 200 ramp 100
speed   @4500 100 ramp 100
```
- At 61 m the 35° half-angle spans y −80.7 … +4.7 m. That holds pillar D at y −70 and the landing at y −10 … −5.
- The 26.2° vertical half-angle spans z 15 … 75 m, which holds the orb at 67.5, the apex at 49 and the roof at 36.
- The ground under the eye is at z 2.4 m (`learn08-grapple-1` SURF row).

`sn_b.track.ubd`: a follow camera on the light's right, behind and above, double speed after the burst:
```
follow  @0 0 eye 12000,-6000,3000 at 0,10000,0 fov 70
speed   @1000 200 ramp 100
```

`sn_d.track.ubd`: the same rig and speed for leg D:
```
follow  @0 0 eye 12000,-6000,3000 at 0,10000,0 fov 70
speed   @1000 200 ramp 100
```

The rig uses the view yaw only (`cameraTrackShot`, `k_follow`). The yaw is constant in both scenes: 180 in `sn_b` and 0 in `sn_d`. So the camera sits north of the westbound B jumper and south of the eastbound D jumper.

### Captures

All captures use config `config`.

| name | scene | track | rec from–to | HUD | size | expected raw |
|---|---|---|---|---|---|---|
| `c4_pov` | `s4` | `s4_pov` | 0–7000 | `keys` | 1536x1080 | 6034 ms |
| `c4_tp` | `s4` | `s4_tp` | 1500–7000 | `no` | 1536x1080 | 4534 ms |
| `cn_b` | `sn_b` | `sn_b` | 0–8900 | `no` | 1920x1080 | 4967 ms |
| `cn_d` | `sn_d` | `sn_d` | 0–9900 | `no` | 1920x1080 | 5467 ms |

Raw lengths count each 100 ms ramp at its average speed (67 ms). Key moments in raw ms:
- `c4_pov`:
  - the F badge lit from 190 to 1990, with the aim help showing the X until 1090 and the orb after it;
  - cast 2000, attach 2510;
  - double speed over raw 2667–3567;
  - the swing's peak at about 3814;
  - the F badge lit again from 3924 to 4074, the rope cut at 3934;
  - landing at 5514.
- `c4_tp`: the same moments minus 1500, from raw 500 (the cast).
- `cn_b`:
  - burst 620;
  - double speed from raw 1067;
  - apex at about 3152;
  - over B at about 4300.
- `cn_d`:
  - burst 1640;
  - double speed from raw 1067;
  - bounce at about 2512;
  - apex at about 4392.

The measured raw lengths go into `SCENES.md`. Earlier captures ran 17–33 ms over the computed lengths, which is fine.

## Blast radius

No header and no Bazel target changes, so the count is 0. The change is 7 files in `tools/capture/advent/08/`, about 30–50 coder turns.

## Derived data

None: no kernel, snapshot, map or baked data is touched. The scene checks pin today's sim. A later sim change that moves them stops the script with its `expected` line, as for points 1–3.

## Acceptance criteria

- `GRAPPLE_CHECKS_ONLY=1 tools/capture/advent/08/grapple.sh` exits 0: `s4`'s exact line and `s4_miss`'s last-line check hold.
- `NOTES_CHECKS_ONLY=1 tools/capture/advent/08/notes.sh` exits 0: the four exact lines hold.
- Both scripts without the variable make their two captures each under `generated/advent/08/`.
- Neither script edits `scene_lib.sh`. Both set `scene08_map=ubd_tutorial` before their first `scene08_run`.
- `SCENES.md` gains "Point 4 and the design note (ubd_tutorial)" with:
  - the scenes in words;
  - the checks;
  - the captures with their measured raw lengths and speed spans;
  - a note that `c4_pov`'s F badge is the rectangle `1324,1038,22,20`, as for points 1 and 3 (re-checked on the still below);
  - the stills below with what each shows, and any fallback applied.
- Stills (raw ms):
  - `c4_pov` at 600: the F badge lit; the grapple aim line ends in a red X beside the orb;
  - `c4_pov` at 1500: the aim line ends in the orb;
  - `c4_pov` at 2700: the rope attached to the orb, the view swinging;
  - `c4_pov` at 5600: on the roof, no rope;
  - `c4_tp` at 1500: the light on its rope below the orb, pillar D and the roof edge in frame;
  - `c4_tp` at 2500: the light off the rope over the roof;
  - `cn_b` at 620: the burst under the light's feet on pillar A;
  - `cn_b` at 4300: the light high over B's tube;
  - `cn_d` at 2512: the light on the pad;
  - `cn_d` at 5400: the light over or on pillar D.
- **Fallbacks** (no question needed; record each one applied in `SCENES.md`):
  - If `c4_pov` shows no aim help at 600 or 1500 (the replay capture does not draw it), keep the capture. Note in `SCENES.md` "the aim help is not drawn in replay captures", and name it in the hand-off so the orchestrator opens an issue. L-08-asm then decides about the "visual guidance" line.
  - If the light in `c4_tp` is smaller than about 30 px tall at 1500, move the eye to `200000,-40000,50000` (48 m out; the span y −73.6 … −2.4 m still holds D and the landing).
  - If a follow eye in `cn_b` or `cn_d` sits inside a pillar or the tube, change its `eye` to `14000,-10000,5000`.
- No file outside `tools/capture/advent/08/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: there is no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-80 covers video 08's point 4 and the design-note footage. With a display, from the repo root, run `tools/capture/advent/08/grapple.sh`, then `tools/capture/advent/08/notes.sh`. Both end without an error line, and the clips are in `generated/advent/08/`.
- Correct:
  - In `c4_pov` the light on the pillar holds the arm key. The aim line first ends in a red X beside the orb, then in the orb. On release the hook flies, the light swings up and forward, and a tap lets the rope go near the top so that the light drops onto the roof.
  - `c4_tp` shows the same swing from the side.
  - In `cn_b` a grenade bursts under the light right after it lifts off, and it climbs far over the tall tube on the next pillar.
  - In `cn_d` the light throws onto the pad below, drops onto it, bounces up and lands on the far pillar.
- Wrong:
  - the rope still attached after the tap;
  - the light dropping off the roof's far side;
  - the burst beside the light instead of under it.

No existing step is superseded.

## Sequencing

1. `grapple.sh` with both scenes and the checks; `GRAPPLE_CHECKS_ONLY=1` passes.
2. `notes.sh` with both scenes and the checks; `NOTES_CHECKS_ONLY=1` passes.
3. The four tracks, then the captures. View the stills and apply the fallbacks if needed.
4. `SCENES.md`.

The tree is green after every step (no target). This plan's files are disjoint from every other open plan's.

## Out of scope / follow-ups

- **L-08-coda** (`PLAN-advent-08-coda`, next): a light swoops in from behind (real jetting approach, developer's decision), grapples the flag thrown in 1d in flight, skis down the west basin and jets up the central plateau towing it. It needs a probe search over the approach, the cast timing and the tow route. Runway round 14's standing cast is its starting point.
- A `grapple` trace line in `appendTrace`. The coda plan needs it to pin the hook on the flag, and adds it there.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; the scripts follow `weapon.sh`.
- [x] Every number comes from probes `learn08-grapple-1`/`-2` (BASE `199cf33`, sanity rows passed with the 3010 ms ctf shift) or from the runway and `08/SCENES.md`. Raw lengths and moments were recomputed from the speed keys.
- [x] Track budgets use the 35°/26.2° (1536x1080) and 35°/21.5° (1920x1080) half-angles. The ground under `s4_tp`'s eye was measured.
- [x] Manoeuvre premises (miss offset, rope cut, roof landing, leg B clearance, leg D bounce) carry probe results. The aim help in a replay capture is checked on stills, with a written fallback.
- [x] Playtest step absolute; P-REP-80 is the next free id; issue ids exist.
- [x] Times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No new dependency edge; no target.
- [x] Open questions empty.
