# PLAN-advent-08-coda: video 08 coda clips (the grapple tows the thrown flag)

Status: ready
Pair: low
Backlog source: `docs/backlog/advent-learning-arm-slot.md` ("design pt2: ... a light swooping in from behind after the windup d) scene and grapples the thrown flag mid flight, before skiing down the bowl and jetting up the central hill"), refined in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 08: arm slot", row "coda"; piece L-08-coda)
Concept sources:
- `guidance/unbound - weapons - public summary.csv` row "grappling hook": "only clamps to 'hard' materials (this includes players and flags)";
- `guidance/unbound - loadout.csv` row "very special: the arm slot" / "general": "... there are alternatives for very specialized roles that can, however, not effectively play the usual objective: the flag."

No deviation file touches these rows. `guidance/under-playtest-grapple-shot-count.md` does not matter here: the scene uses one cast.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Two clips for the coda's design card, "no grapple cap ... except shenanigans": first person on the left, a camera to the side on the right.
- A team-2 light stands on top of the team-1 flag building. Under it, a teammate in the upper door throws the team-1 flag, as in scene 1d.
- The light jumps off the top and swoops after the flag. It hooks the flag in mid-air with the grapple and tows it 36 m away from where it would have landed.
- The grappler cannot carry the flag, but it can move it.

**Developer decisions** (planning session):
- The approach is a real airborne swoop. The only measured swoop that reaches the flag starts on the building's top, behind the thrower. Coming from the ground behind the building over the top never gets within the rope's 40 m.
- The coda shows a short tow, not the draft's "ski down the bowl, jet up the central hill". The longer route cannot be scripted today: once the hooked flag touches the ground it almost anchors the light (see "For the orchestrator").

## Scope

- In:
  - `tools/capture/advent/08/coda.sh`: scene `s_coda`, its checks, and the captures `c_coda_pov` and `c_coda_tp`;
  - the new track `tools/capture/advent/08/s_coda_tp.track.ubd`. The first-person capture uses the existing `pov.track.ubd`;
  - a new section "Coda: the grapple tows the thrown flag" in `tools/capture/advent/08/SCENES.md`.
- Out:
  - the coda's design card text and its `lesson.json` entry (L-08-asm);
  - any C++ change. That includes the `grapple` trace line, which the probes used and the checks below do without;
  - the tow route to the plateau;
  - any edit to `scene_lib.sh` or the other 08 scripts.

## Current state

- **`08/scene_lib.sh`:** the helpers `scene08_setup`, `scene08_run` (default map `dangerous_crossing_t1`), `scene08_expect_trace` (`grep -qxF`) and `scene08_capture`.
  - `weapon.sh` is the model to follow: checks before captures, a `*_CHECKS_ONLY=1` variable, the same header comment style.
  - The time rule of `08/SCENES.md` holds: in `ctf` the trace `tick` is scene ms + 3010, and recording ms = scene ms − 10. Times below are scene ms unless marked rec or raw.
- **Scene 1d** (`throw.sh` `s1d`): the ego is a team-2 light carrying the team-1 flag 7 m inside the +axis upper door at (−174488, −159866, 140486). It taps the arm key at 300; the flag leaves at 860 and rests at (−188190, −125507, 106810) from 4280.
  - Here the thrower is agent 1 with the same pose and keys. An agent's throw rests at the same point: runway round 9, re-measured in `learn08-coda-1` (sanity row, rest from 4280).
- **Grapple** (`src/unbound/physics/grapple.hpp`):
  - the hook leaves at the shooter's velocity plus 80 m/s along the view (`hookLaunchVelocity`);
  - it attaches to `k_flying` and `k_dropped` flags (`grappleCast`);
  - the rope range is 40 m (`unbound/common/weapon/grapple.hpp`).
- **Hooked flag:** `applyGrappleTethers` (`src/unbound/physics/grapple_step.hpp`) pulls the hooked flag along the rope. A flag on the ground is relaunched every other tick, so after the landing the trace shows its phase alternating `dropped`/`flying` every 10 ms.
- **Track grammar** (`src/unbound/shell/camera_track.hpp`): `look_at @<ms> <id> eye <x,y,z> [fov]` keeps a fixed eye aimed at the agent's capsule centre, and is never clipped.
  - Track fov is horizontal.
  - At 1920x1080 the half-angles are 35° horizontal and 21.5° vertical.
- **Design-card clips** are fitted into 956 × 536 (`tools/capture/advent/LESSON.md`), so they are captured at 1920x1080. Both clips of a card play the same `duration_ms` from their `in_ms`.

## Design

### Measured results

The probes are `learn08-coda-1` to `-4`, BASE `1b0b403`, output in `probes/learn08-coda-{1..4}/output.txt`. They all ran `scene_replay --mode ctf` with the exact arguments below.

Sanity rows passed:
- the agent-thrown flag rests at (−188190, −125507, 106810) from 4280;
- runway round 14's standing cast hooks the flag (kind 3) at 2180 and leaves it at (−187751, −135544, 103680);
- every round reproduced the pick: cast 1240, attach 1410, kind 3.

**Swoop pick** (`learn08-coda-1`, the rule fixed before the run: airborne, ≥ 8 m/s, most hooks among the 25 neighbouring aims at ±1° yaw and pitch):
- The light starts on the building's top at (−168375, −163277, 151500), facing yaw 125.
- It jumps at 500 with forward, jet and lift.
- It turns its view down at the flag at 1150 (`look:138.08,-74.16`). The arm key, pressed at 740, casts at 1240.
- The hook attaches to the flag at 1410. The light is then 14.3 m from the flag, airborne at 16.9 m/s.
- All 25 aims within ±1° hook.
- Of the 10 approaches, the 4 that start on the ground behind the building never come within 40 m with a solvable aim.

**The tow** (`learn08-coda-4`, run as below to 7000):

| scene ms | light (x, y, z) mm | speed m/s | flag | light–flag |
|---|---|---|---|---|
| 500 | (−168375, −163277, 151486) | 0 | carried by agent 1 | 13.0 m |
| 1500 | (−174992, −154309, 157638) | 20.0 | flying, hooked | 14.7 m |
| 2500 | (−188095, −138559, 155141) | 22.3 | flying | 9.3 m |
| 3500 | (−200702, −123137, 142512) | 25.1 | flying | 13.9 m |
| 4250 | (−208946, −112652, 127878) | 27.9 | flying | 11.0 m |
| 4500 | (−206963, −111721, 125743) | 13.2 | down on the slope | 7.3 m |
| 5250 | (−203221, −110636, 121262) | 0.7 | dragged in place | 13.1 m |
| 7000 | (−203137, −110640, 121158) | 0.1 | at (−211125, −111546, 131441) | 13.1 m |

- The rope stays on the flag from 1410 to the end.
- The light takes 66 environment damage on landing, at 4260.
- The flag ends 36.4 m from its untowed rest.
- **Not the draft's route** (`learn08-coda-2`, `-3`): steering toward the basin after the hook cannot turn the airborne light. Once the flag is on the ground, the light crawls at 1–4 m/s even downhill with ski and jet, or the rope comes off.

### Scene (`coda.sh`)

After `scene08_setup coda` (map default `dangerous_crossing_t1`):

```sh
scene08_run s_coda --mode ctf --suit light --ego-team 2 --arm-item grapple \
    --spawn-xy -168375,-163277,151500 --until 7000 \
    --do look:125,0@0 --do jump@500 --do move:f:4000@500 --do jet:1500@500 \
    --do thrust_z:u:600@500 --do throw_hold:150@740 --do look:138.08,-74.16@1150 \
    --agent suit=light,team=2,x=-174488,y=-159866,z=140486,flag=1,name=thrower \
    --do 1:look:110.84,20@0 --do 1:throw_hold:150@300
```

`name=thrower` labels the agent only. The probes ran without it. If it changes any check line, drop it and say so in the hand-off.

### Checks

Exact lines (`scene08_expect_trace`):

| line | meaning |
|---|---|
| `event flag thrown 1 1 2` | agent 1 (team 2) throws the team-1 flag (at 860) |
| `event damage 0 0 66 environment` | the light's landing on the slope (at 4260) |
| `agent 0 2 -203137 -110640 121156 13 -38 -186 434 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` | the light at the run's last tick |
| `flag 0 1 flying 0 -211125 -111546 131441` | the towed flag at the last tick, 36.4 m from its untowed rest |

- The last two lines each occur once, at the final tick. Both the light and the flag still creep while the rope pulls, so there is no resting line.
- They pin the whole run. A changed hook or tow moves both, and an unhooked flag would rest at 1d's point instead.
- Do not check a flag phase after 4500: it alternates every tick.

After the checks the script prints `echo "coda: all checks pass"`, then stops if `CODA_CHECKS_ONLY=1`.

### Track

`s_coda_tp.track.ubd` (with its `#` comment line in the style of `s3a.track.ubd`):
```
look_at @0 0 eye -148600,-111000,150000 fov 70
```
- The eye stands 45–55 m to the right of the light's flight line, about 46 m over the ground below it (z 104451, `learn08-coda-4` SURF), and keeps the light in the centre.
- The light stays 48.4–64.4 m from the eye over the whole run. The flag is at most 14.7 m from the light, so at 48 m it lies within 17° of the view axis, inside the 21.5° vertical half-angle.

### Captures (config `config`, HUD `no`, 1920x1080)

| name | scene | track | rec from–to | expected raw |
|---|---|---|---|---|
| `c_coda_pov` | `s_coda` | `pov` | 300–5300 | 5000 ms |
| `c_coda_tp` | `s_coda` | `s_coda_tp` | 300–5300 | 5000 ms |

Key moments (raw = scene − 310):
- 190: the jump;
- 550: the flag leaves the door;
- 840: the view turns down at the flag;
- 930: the cast;
- 1100: the hook on the flag;
- 3950: the light hits the slope;
- 4190: the flag comes down;
- from about 4940: both nearly still.

The measured raw lengths go into `SCENES.md`.

## Blast radius

No header and no Bazel target changes, so the count is 0. The change is 3 files in `tools/capture/advent/08/`, about 20–30 coder turns.

## Derived data

None. The checks pin today's sim. A sim change that moves them stops `coda.sh` with its `expected` line.

## Acceptance criteria

- `CODA_CHECKS_ONLY=1 tools/capture/advent/08/coda.sh` exits 0 with the four exact lines.
- `coda.sh` without the variable writes `c_coda_pov.mp4` and `c_coda_tp.mp4` to `generated/advent/08/`.
- `SCENES.md` gains "Coda: the grapple tows the thrown flag" with:
  - the scene in words;
  - the checks;
  - both captures with their measured raw lengths;
  - the stills below with what each shows;
  - any fallback applied.
- Stills (raw ms):
  - `c_coda_pov` at 600: the flag in the air below and ahead;
  - `c_coda_pov` at 1200: the rope from the view down to the flag;
  - `c_coda_pov` at 3000: the flag on the rope, the slope coming up;
  - `c_coda_tp` at 150: the light on the building's top;
  - `c_coda_tp` at 1200: the light in the air with the rope to the flag;
  - `c_coda_tp` at 4500: light and flag on the slope, joined by the rope.
- **Fallbacks** (no question needed; record each one applied in `SCENES.md`):
  - If terrain or the building hides the light in `c_coda_tp` at 150 or 4500, raise the eye to z 165000, keeping x and y.
  - If `c_coda_pov` at 1200 shows no rope or flag (the view pitched 74° down sees only the body), keep the capture and note it. L-08-asm then puts the third-person clip on both sides or picks other `in_ms`.
- No file outside `tools/capture/advent/08/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: there is no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-81 covers video 08's coda footage. With a display, from the repo root, run `tools/capture/advent/08/coda.sh`. It ends without an error line, and the clips are in `generated/advent/08/`.
- Correct:
  - In `c_coda_tp` a light jumps off the top of the flag building as a teammate below throws the flag out of the upper door.
  - The light flies after the flag, a rope shoots out and catches the flag in the air, and the flag is pulled along behind the light until both come down on the slope, still joined by the rope.
  - `c_coda_pov` shows the same from the light's eyes: the flag below, the rope reaching it.
- Wrong:
  - the rope catching the ground or the building instead of the flag;
  - the flag landing on its own and lying still;
  - the rope gone after the landing.

No existing step is superseded.

## Sequencing

1. `coda.sh` with the scene and the checks; `CODA_CHECKS_ONLY=1` passes.
2. The track, then the captures. View the stills and apply the fallbacks if needed.
3. `SCENES.md`.

The tree is green after every step. The files are disjoint from every other open plan's, including `PLAN-advent-08-grapple`, which touches only its own scripts, tracks and a separate `SCENES.md` section. If both run at once, the orchestrator merges the two `SCENES.md` sections.

## For the orchestrator: issue to open

The planner cannot write issue files. This one was found by `learn08-coda-2`/`-3` (BASE `1b0b403`); this plan does not depend on it.

- **Title:** a grapple-towed flag on the ground almost anchors the grappler. Suggested severity `low`, area simulation.
- **Where:** `src/unbound/physics/grapple_step.hpp` `applyGrappleTethers`, the dragged `k_dropped` flag relaunched every other tick.
- **Seen:**
  - A light hooked to the team-1 flag on the slope below the team-1 flag building of dangerous_crossing_t1 moves at 1–4 m/s while holding forward, ski and jet toward lower ground, and the flag follows at the rope's length.
  - In other runs the rope clears about 2 s after the flag lands.
- **Why it matters:** the design row "grappler cannot carry the flag but can tow it" (runway "Grapple arm") suggests a tow that moves. Today a tow only works while the flag is in the air.
- **Done when:** decided whether a ground tow should move at a running pace. If yes, a hooked flag on the ground follows a light skiing downhill at a speed the issue names.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; the script follows `weapon.sh`.
- [x] Every number comes from probes `learn08-coda-1` to `-4` (BASE `1b0b403`, sanity passed), the runway or `08/SCENES.md`. The raw moments were recomputed as scene − 310.
- [x] Swoop, hook margin, tow, camera distance and ground under the eye carry probe results. Framing has stills and written fallbacks.
- [x] Developer decisions recorded: real swoop, short tow.
- [x] Playtest step absolute; P-REP-81 follows P-REP-80 of `PLAN-advent-08-grapple`.
- [x] Times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No new dependency edge; no target.
- [x] Open questions empty.
