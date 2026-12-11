# PLAN-advent-06-s5cam: video 06 scene 5, a camera that shows the dash lead

Status: ready
Pair: low (one track line, one capture re-run, one notes section; every value is written below)
Backlog source: `docs/plans/PLAN-RUNWAY-advent-learn.md`, piece L-06-rest (scene 5, "the dash pulls ahead"); the art critic's note on the merged scene 5 capture.
Concept sources: as `PLAN-advent-06-rest.md`.
Owner of the plan: planner + developer. Coder and reviewer read it; the orchestrator trims it as sections land.

Waits for: nothing (scenes 3–5 are on `main`). `PLAN-advent-06-asm.md` waits for this plan.

## Goal

In `s5_dash`, the dash's lead must read on screen. Today the fixed `look_at` eye turns with the dasher, and the lead is hidden:
- the dash's gain is mostly in depth from that eye;
- the two agents cross on screen around raw 2300–2600, overlapping each other and the tower;
- the lead reads only from about raw 2900.

The new camera travels beside the jetter, south of both lanes. The jetter stays put on screen, and the dasher pulls away to the right.

## Scope

- In scope:
  - the `look_at` line of `tools/capture/advent/06/s5_look.track.ubd`;
  - a re-run of `tools/capture/advent/06/rest.sh`;
  - the scene 5 parts of `tools/capture/advent/06/SCENES.md`: the camera line, the raw length and the stills.
- Out of scope:
  - the scene 5 run, its checks and the speed keys;
  - the capture window 0–5110;
  - scenes 3 and 4, and `lesson.json` (`PLAN-advent-06-asm.md`);
  - the dash's cyan overcharge shell (narrated in 06-asm) and the grey trail streaks (an effects matter, not a scene one).

## Current state

- `tools/capture/advent/06/s5_look.track.ubd` holds:
  ```
  look_at @0 0 eye -170395,-510377,124488 fov 60
  speed   @0 200
  speed   @1650 100 ramp 200
  speed   @2050 50 ramp 100
  speed   @2550 100 ramp 100
  ```
  It has comment lines above these.
- `rest.sh` captures `scene06_capture s5_dash s5 s5_look 0 5110 keys 1536x1080 config` into `generated/advent/06/` of the checkout it runs in (`scene_lib.sh`, `cd "$(git rev-parse --show-toplevel)"`). It also runs the scene 5 checks.
- `SCENES.md` records `s5_dash` with raw length 4716 ms and lesson window 100–4716. Its Cameras section has the `s5_look` paragraph, and its Stills table has four `s5_dash` rows.
- Scene 5 run, from `SCENES.md`:
  - agent 0, the core medium dasher, is on the near lane at (−191000, −492377);
  - agent 1, the deep medium jetter, is on the far lane at (−191000, −482377);
  - both face yaw 0 (+x);
  - the apex is A = 2150; the jetter lands at 4710 and the dasher at 4810.
- The track grammar has `follow @ms [blend] <id> eye <r,f,u> at <r,f,u> [fov]`:
  - eye and target are offsets from the agent's feet in its frame from the view yaw (right, forward, up);
  - the fov is horizontal;
  - the eye is clipped against the map.

## Design

Replace the `look_at` line with:
```
follow  @0 1 eye 24000,3000,8735 at 5000,4000,1000 fov 60
```
and its comment with:
```
# s5_look.track.ubd: scene 5, the camera travels beside the jetter (deep medium, far lane) from the
# south, so the dasher (core medium, near lane) pulls away to the right; the disc jump at double speed,
# the two jet taps at half speed, the race at normal speed.
```

The geometry:
- The jetter faces yaw 0, so its frame is fixed: right = −y, forward = +x.
- The eye is 24 m to its right (south, 14 m beyond the dasher's lane), 3 m ahead and 8.7 m up (20°).
- The target is between the lanes, 4 m ahead, 1 m up.

Probe `learn06-stage-10` (BASE `54be92e`; `probes/learn06-stage-10/`) fitted the eye. Its sanity reproduced round 7's landings: 2660 ms / 43291 mm for the dasher and 2560 ms / 34302 mm for the jetter.
- It tried eye distances 16, 20, 24, 28, 32 and 40 m. 24 m is the nearest that meets both rules from 0 to 300 ms after the later landing:
  - both agents' feet and heads stay inside 80 % of the frame (worst 0.74);
  - their centres stay at least 0.15 apart from A to the jetter's landing (minimum 0.48).
- The agents are 96–141 px tall at 1080.
- Screen positions (ndc, +y up). The jetter holds at (−0.30, +0.17). The dasher is at:

  | sim ms | about raw ms | dasher (ndc) |
  |---|---|---|
  | 2150 (A) | 1290 | (−0.41, −0.31) |
  | 2650 | 2220 | (+0.11, −0.29) |
  | 3150 | 2720 | (+0.53, −0.28) |
  | 3650 | 3220 | (+0.60, −0.27) |

  The dasher stays above the key caps. The raw times follow from the unchanged speed keys: sim t ≥ 2650 is raw t − 426.
- The camera stops with the jetter when it lands (sim 4710, raw about 4284), and the dasher comes down about 9 m further on.
- **Clearance:** the follow eye's clearance was not measured by a drop run.
  - Its lowest point is z 105.7 m, at the jetter's landing.
  - The old fixed eye in the same strip south of the lanes had the ground at about z 96.5 m, so about 9 m margin.
  - If a still shows the camera pulled in (the agents suddenly much larger), record it in `SCENES.md` and keep the offsets.

The span and the speed keys are unchanged, so the raw length stays 4716 ms (span / speed + one frame) and the lesson window stays 100–4716.

### Blast radius

- No target and no code change: 2 files in `tools/capture/advent/06/`.
- About 15 coder turns. The longest is `rest.sh` (a few minutes with a display).

### Derived data

- `generated/advent/06/s5_dash.mp4` and its stills are regenerated, in scope.
- The main checkout's copy is regenerated by the orchestrator after the merge, before `PLAN-advent-06-asm.md` renders (see Sequencing).
- No snapshot, kernel or version change.

## Acceptance criteria

- `s5_look.track.ubd` holds exactly the `follow` line above and the four unchanged `speed` lines; its comment says the camera travels beside the jetter.
- `tools/capture/advent/06/rest.sh` exits 0 in the coder's worktree, with its scene checks passing unchanged.
- `SCENES.md`:
  - The Cameras `s5_look` paragraph gives the `follow` line and its geometry: 24 m south of the jetter, 20° down, the jetter fixed on screen, the dasher pulling right.
  - The captures table records the measured raw length of `s5_dash`.
  - The Lesson windows line gives `s5_dash` 100 to that length.
- Stills of `s5_dash` (`ffmpeg -ss` into `generated/advent/06/stills/`) replace the four old `s5_dash` rows in the Stills table, each with what it showed:
  - raw 1650: the dash, the dasher in its cyan capsule beside the jetter, JET and FWD lit;
  - raw 2700: the dasher clearly right of the jetter, both clear of each other and of the caps;
  - raw 4500: both landed, the dasher further right;
  - a strip at 800 / 1650 / 2200 / 2700 / 3500 / 4500.
- No other file changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no code. `rest.sh`'s scene checks are the validation.

## Playtest steps

P-REP-69 (video 06, scene 5 camera):
1. From the main checkout with a display, run `tools/capture/advent/06/rest.sh`.
2. Watch `generated/advent/06/s5_dash.mp4`.
   - **Correct:**
     - both mediums rise on their discs;
     - JET blinks twice for the near one (core, whose keys the caps show), and it pulls away to the right while the camera travels with the far one (deep: near-black with orange trim);
     - the far one lands first and the camera stops; the near one lands further right.
   - **Wrong:**
     - the two agents overlapping on screen during the race;
     - the camera jumping in toward the agents (eye clipping);
     - an agent leaving the frame.

## Sequencing

1. Edit `s5_look.track.ubd` (the line and the comment).
2. Run `rest.sh` in the worktree (needs a display), extract the stills and view them.
3. Write the scene 5 parts of `SCENES.md`.

After the merge, the orchestrator re-runs `rest.sh` in the main checkout, so that `generated/advent/06/s5_dash.mp4` is the new capture before 06-asm renders.

## Open questions

None.

## Ready checklist (planner)

- [x] Every value is written down; the follow offsets come from probe `learn06-stage-10` (BASE `54be92e`, sanity MATCH, no prober fixes).
- [x] The raw length is unchanged by construction (same span, same speed keys), so `PLAN-advent-06-asm.md`'s windows hold.
- [x] P-REP-69 is free (`docs/PLAYTEST.md` and the plans use up to 68).
- [x] Not established: the follow eye's ground clearance (estimated about 9 m; the stills show whether clipping acts).
