# PLAN-advent-08-redo-p3: video 08 rework, point 3 (weapon arm parade and ballistic guidance)

Status: ready
Pair: low
Backlog source: `docs/backlog/advent-learning-improve-08.md`:
- "arm gun parade on bridge: cut the first person part";
- "ballisitic guidance: ego shall stand more central on the bridge, aim on the green ground in front of base, do a slow sweep to the side (range increases, and the crosshair raises continuously); fire all the while, showing that it hits, until it doesnt".

Concept sources: as for the original footage (`guidance/unbound - gunplay.csv` row "the arm slot"). No row changes.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Point 3 of video 08 loses its first-person parade shot. Its guidance shot becomes one continuous sweep: the medium stands at the bridge's centre and turns its view slowly to the side while firing every 0.7 s. The laser mark on the ground recedes, the guided crosshair rises, the rounds land on the mark, and from some shot on the mark is out of reach and they burst in the air.

This is the fourth of five video-08 rework plans. It uses `scene08_sweep` from `PLAN-advent-08-redo-p4`, which lands first.

## Scope

- In, under `tools/capture/advent/08/`:
  - `weapon.sh`: delete the `c3a_pov` capture; rewrite `s3b`, its checks and its capture;
  - `s3b_pov.track.ubd` rewritten;
  - `lesson.json`: delete the `c3a_pov` segment; rewrite the `c3b_pov` segment;
  - `SCENES.md`: the point-3 section.
- Out:
  - `s3a`, `c3a`, `c3c_pov`, `c3c` (the rail plan rewrites 3c);
  - other scripts; any C++ or `lesson.py` change.

## Current state

- `weapon.sh` `s3b`: the medium at bridge2's start slab (−57180, −21663) fires four aimed shots along the deck (`08/SCENES.md` point 3).
- Bridge2 (the team-1 bridge, `world/dangerous_crossing_t1_test.cc` `k_bridges`): start (−55764, −20275) in world, along (−0.5808, −0.8141), deck top z 99963.
- The guided launcher:
  - a guided gravity round lands on the laser mark while the mark is in reach;
  - otherwise it flies the farthest arc and bursts at its 2 s hard fuse (`docs/status/combat.md` "Wrist laser and laser ballistic aim"; `fuse.hpp` `grenade_launcher_s` hard fuse 2 s);
  - the crosshair is raised by the launch tilt, with an X while the mark is out of reach (`docs/status/presentation.md` "Crosshairs").
- `scene08_sweep` (from `PLAN-advent-08-redo-p4`) prints per-tick, smoothstep-eased `look` actions.
- `lesson.json`:
  - `c3a_pov` is the first point-3 segment (`in_ms` 100, `out_ms` 2499, an F-badge box);
  - `c3b_pov` is `in_ms` 100, `out_ms` 8300 with four `x2` marks.

## Design

Numbers come from probes `redo08-p12-2` (static laser range from the bridge centre), `-3` and `-4` (the sweep fired for real) (`probes/redo08-p12-{2,3,4}/`, BASEs `d555037`, `f5283e2`). Round 3's sanity rows reproduced today's `s3b` checks.

### Where the sweep points

The medium stands at bridge2's centre, 57 m along the deck: (−88870, −66679), deck z 99963.
- At pitch −8 the laser meets the ground off the deck's south-east side, 91 m out at yaw −75 and 152 m at yaw −35 (round 2 range table).
- Toward the team-1 base (yaw −100 … −80) the rounds flew the farthest arc and burst in the air from the first shot (round 3, `s3bn_a`), so the sweep stays east of that.
- Measured (round 4, variant a): firing every 700 ms from 1700 to 9400 while the view sweeps yaw −75 → −35 at pitch −8 over 1500–9500:
  - shots 0–8 land 1350–1720 ms after their fire, on the mark;
  - shots 9–11 burst exactly 2000 ms after their fire, in the air;
  - no ground hit comes after the first air burst.
- Variants b (−75 → −30) and c (−72 → −32) gave the same 9 + 3 split. So the split is not sensitive to the end yaw within 5°.

```sh
mapfile -t s3b_sweep < <(scene08_sweep -75 -8 -35 -8 1500 9500)
s3b_fire=()
for t in $(seq 1700 700 9400); do s3b_fire+=(--do "fire@$t"); done
scene08_run s3b --mode ctf --suit medium --ego-team 2 \
    --weapons sword,pistol,disc_launcher_s,grenade_launcher_m,none,grenade_launcher_s --arm-item weapon \
    --spawn-xy -88870,-66679 --until 12500 \
    --do switch:5@0 --do throw_hold:150@0 --do laser:100@300 --do look:-75,-8@0 \
    "${s3b_sweep[@]}" "${s3b_fire[@]}"
```

Checks (replace today's four `s3b` lines):

| line | meaning |
|---|---|
| `event explosion 0 0 launcher_grenade -65434 -153719 89187` | the first shot on the ground |
| `event explosion 0 8 launcher_grenade -5366 -142964 85971` | the last shot on the ground |
| `event explosion 0 9 launcher_grenade 13111 -148339 87385` | the first air burst |
| `agent 0 2 -88870 -66679 99963 0 0 0 1500 500 2000 5 grenade_launcher_s 4 weapon 0 0 0 0 0 0 0` | the medium never moves |

Plus a timing check written as a loop in the style of `weapon.sh`'s fire checks:
- for k = 0 … 11, the scene time of `event explosion 0 k launcher_grenade` minus that of `event fire 0 k launcher_grenade` is below 2000 for k ≤ 8 and equal to 2000 for k ≥ 9;
- scene time = 10 × (number of `tick` lines up to and including the event's block);
- failure message: `weapon: scene s3b: shot <k> burst at <dt> ms`.

The `s3a` checks are unchanged. The summary echo names the counts.

### Capture

`s3b_pov.track.ubd`:
```
# s3b_pov.track.ubd: scene s3b in the medium's first person; double speed through the middle of the sweep (rec 3200 to 7300).
pov     @0 0
speed   @3200 200 ramp 100
speed   @7200 100 ramp 100
```

`scene08_capture c3b_pov s3b s3b_pov 1000 10800 keys 1536x1080 config`:
- raw = (3200 − 1000) + 67 + (7200 − 3300) / 2 + 67 + (10800 − 7300) = 7784;
- key moments (raw), rec = scene − 10:
  - shot 0 fired at rec 1700 → 700, its burst at rec 3050 → 2050;
  - double speed 2200–4284;
  - shot 9 (the first out of reach) fired at rec 8000 → 4984;
  - its air burst at rec 10000 → 6984;
  - shot 10's air burst at rec 10700 → 7684.

Delete `scene08_capture c3a_pov …`.

### Lesson

- Delete the `c3a_pov` segment. `c3a` becomes the first point-3 segment; the number of runs is unchanged.
- `c3b_pov`: `in_ms` 100, `out_ms` 7700, `marks` `[{"from_ms": 2200, "to_ms": 4284, "kind": "fast", "label": "x2"}]`. Body and note ("with ballistic guidance") unchanged.
- Length change: −(2499 − 100) + (7600 − 8200) = −2999 ms.

### Blast radius

No target, no header. Four files (`weapon.sh`, `s3b_pov.track.ubd`, `lesson.json`, `SCENES.md`). About 25–40 coder turns.

### Derived data

`weapon.sh`'s `s3b` checks, as listed.

## Acceptance criteria

- `WEAPON_CHECKS_ONLY=1 tools/capture/advent/08/weapon.sh` exits 0 with the lines and the timing loop above.
- The full script writes `c3a` and `c3b_pov` (raw within 50 ms of 7784) and no `c3a_pov`.
- `lesson.py 08 --dry-run`'s `total_ms` is exactly 2999 below the same command on this plan's base commit.
- `SCENES.md` point 3 describes the new `s3b`, the checks, the capture with its measured raw length, the speed spans, and these stills (raw ms) with a verdict each:
  - 600: the laser mark on the ground off the bridge, the crosshair raised above centre with its link line;
  - 2050: the first burst at the laser's end;
  - 4900: the crosshair higher than at 600, still with its centre tick;
  - 5000: the X in place of the centre tick;
  - 6984: the burst in the air short of the laser's end.
- No file outside `tools/capture/advent/08/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no public function and no target.

## Playtest steps

P-REP-86. Video 08 point 3 footage. With a display, from the repo root, run `tools/capture/advent/08/weapon.sh` and watch `generated/advent/08/c3b_pov.mp4`.
- Correct: from the middle of the bridge the view turns slowly to the right across the ground beside the bridge, firing about every 0.7 s. Each round lands on the laser's dot while the crosshair rides higher. Then the centre tick becomes an X, and the next rounds burst in the air short of the dot.
- Wrong:
  - a round landing beside the dot while the tick shows;
  - a ground hit after the X appears;
  - the view jumping instead of turning.

## Sequencing

1. `weapon.sh` (`s3b`, the checks; delete `c3a_pov`) and `s3b_pov.track.ubd`; run `WEAPON_CHECKS_ONLY=1`.
2. The captures and stills.
3. `lesson.json`, the dry run, `SCENES.md`.

Each step leaves a green tree. Land after `PLAN-advent-08-redo-p4` (it defines `scene08_sweep`).

## Out of scope / follow-ups

- The sweep's direction is off the bridge's side, not straight at the team-1 base: rounds aimed at the ground near the base (yaw −100 … −80) burst in the air from the first shot. Why the guided solve finds those marks out of reach at 60–65 m, when it reaches 115 m elsewhere, was not measured. It is a candidate backlog note for the developer, not part of this plan.
- `PLAN-advent-08-redo-rail` (3c) follows.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function.
- [x] The sweep was fired in the sim (round 4, three variants, same split); sanity rows reproduced today's `s3b` checks (round 3).
- [x] Raw length and lesson delta recomputed.
- [x] Playtest absolute; P-REP-86 free.
- [x] Times multiples of 10.
- [x] No target.
- [x] Open questions empty.
