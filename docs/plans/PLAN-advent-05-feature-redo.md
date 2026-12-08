# PLAN-advent-05-feature-redo: "protect yourself" with a drained medium and a six-shot cut

Status: ready
Pair: normal (no C++; a shell script, tracks, JSON and a README, judged from stills)
Backlog source: none; the developer's request in the planning session (12-08): "protect yourself: medium is not low enough. shots/perspectives: start with a short side view of the scene, both facing off; ego perspective light, fires on medium; then ego perspective medium (low health, pulls out buckler, protects himself); 3rd person behind medium looking at shield wall and offender; back to 1st person medium: buckler runs out, then fires his shots) after the first fire, switch to side view." Runway `docs/plans/PLAN-RUNWAY-advent-videos.md` piece V5-redo-feat.
Concept sources: none (video tooling; no game rule changes).
Owner of the plan: planner + developer.

Runs on `main`, not on `feature/advent-videos`. This is the developer's decision (12-08): the scene uses no replay. Probe `advent05v2-4` re-ran the scene on `main` (`af22807`), and every check below passed.

## Goal

Re-cut the first section of advent video 5, `generated/advent/05/feature.mp4`, so that the medium is visibly low before it raises the buckler, and the section follows the developer's six-shot list.
- The light's first magazine now lands in full: the medium's shield goes to 0 and its armour to 6 %.
- The medium then raises the buckler against the second magazine, the buckler breaks on round 14, and the medium kills the light during its reload.

## Scope

- In, all in `tools/capture/advent/05/`:
  - `feature.sh`: the new scene and checks, six captures and the cut.
  - New tracks `feature_side.track`, `feature_light.track`, `feature_medium.track`, `feature_behind.track` and `feature_fire.track`.
  - A rewritten `feature_kill.track`.
  - `feature_wide.track`, `feature_buckler.track` and `feature_pov.track` deleted.
  - `feature_edit.json` and `FEATURE.md`.
- Out:
  - The gameplay section (`PLAN-advent-05-gameplay-redo.md`, which runs in parallel, disjoint files).
  - Assembly: the orchestrator runs it after both plans (see "Assembly").
  - `series.json`, `src/`, `scene_replay` and the capture tools.

## Current state

- `tools/capture/advent/05/feature.sh` and `FEATURE.md` today:
  - Scene: the light (agent 0, team 2) on the +x inner-building roof of `arx_novena_ta` at (184957, −311091) fires one pistol magazine at 500; the medium (agent 1, team 1, armour 4 %, energy 14 %) on the −x roof at (152957, −311091), 32.0 m away, raises the buckler at 600.
  - The buckler breaks on round 15 at 1510, and the medium kills the light at 2040. `main` gives the same numbers (probe `advent05v2-4`, S0).
  - Captures: `wide`, `buckler`, `pov` and `kill`.
  - Checks: `expect` (digest line prefix) and `expect_trace` (whole trace line, `grep -qxF`), stopping before any capture with `feature: scene: expected '<line>'`.
- Why "not low enough": the medium spawns with a full 500 shield. The first scene let only four rounds through before the buckler (shield 368), so its HUD read healthy.
- `advent_config` (`tools/capture/advent/config.sh`) writes the HUD sets `no`, `killfeed` and `ego`. `ego` is the player HUD of whichever agent a `pov` key shows.
- Track grammar (`src/unbound/shell/camera_track.hpp` `parseCameraTrack`):
  - `pose @<ms> eye <x,y,z> at <x,y,z> [fov <deg>]`;
  - `pov @<ms> [<id>]`;
  - `follow @<ms> <id> eye <r,f,u> at <r,f,u> [fov <deg>]`: (right, forward, up) mm in the agent's frame, the eye clipped out of the map;
  - `speed @<ms> <percent> [ramp <ms>]`;
  - every time a multiple of 10.
- Scene trace times start after a 3020 ms pre-roll; digest `t_ms` and capture recording ms are scene ms (probe `advent05v2-1`).
- Every edit list starts each clip at `in_ms` 100 (ISSUE 26-12-06-01). Slowed captures run up to about 80 ms longer than the speed rule (ISSUE 26-12-08-03).

## Design

### Energy, and why the timeline moves 300 ms earlier

Probes `advent05v2-1` to `-3` ran on the branch kernel (BASE `32b0615`); `advent05v2-4` confirmed the chosen scene on `main` (BASE `af22807`). Their outputs are in `generated/probe/advent05v2-1/` to `-4/`.
- A medium's energy regenerates at about 0.70 per ms whatever its starting value. With `energy=0` it holds 7 at t=0, 903 at 1280 and 1197 at 1700 (`advent05v2-2`, H_a8_e0).
- A raised buckler does not regenerate. Each blocked 33-damage pistol round costs about 67 energy (2 per absorbed point plus the 20 per s drain).
- So the break round depends only on the raise time. Raised at 1700 the buckler outlasts a whole magazine, at every starting energy from 0 to 32 % (`advent05v2-1`, `-2`).
- The light's first magazine therefore starts at 200 instead of 500. Raised at 1350, the buckler breaks on round 14 of the second magazine (`advent05v2-3`, Y_R1350_a8; `advent05v2-4`, Y).

### The scene (probe `generated/probe/advent05v2-4/`, scene Y, BASE `af22807`; sanity line passed)

```sh
bazel-bin/tools/scene_replay/scene_replay --out "$scene.ubreplay" \
    --digest "$scene.digest" --trace "$scene.trace" \
    --mode tdm --map arx_novena_ta --viewer 0 --spawn-xy 184957,-311091 --suit light --ego-team 2 \
    --weapons "sword,pistol,disc_launcher_s" --slot 1 --armor 10 --name "deep light" --until 5500 \
    --agent 'suit=medium,team=1,x=152957,y=-311091,yaw=0,weapons=buckler;impaler_m,slot=1,armor=8,energy=0,name=core medium' \
    --do '0:aim_at:1@0,0:fire_hold:1100@200,0:reload@1300,0:fire_hold:1100@2000,0:reload@3100,1:aim_at:0@0,1:melee_hold:1750@1350,1:fire_hold:500@3100'
```

Measured timeline (scene ms = recording ms):

| time | event |
|---|---|
| 200, 270, …, 1250 | the light's first magazine, 16 rounds; each lands 30 ms later |
| 230 … 1280 | all 16 hit the medium: shield 500 → 0, armour 120 → 94 (6 % of 1500) |
| 1300 | the light reloads (to 1950) |
| 1350 | the medium raises the buckler (`event melee 1`); energy 952 |
| 2000 … 3050 | the second magazine; blocks from 2030, 70 ms apart |
| 2940 | round 14: 31 blocked, the buckler breaks (`buckler_block … 1`) |
| 3010, 3080 | rounds 15 and 16 hit the medium's armour |
| 3100 | the light reloads (to 3750); the medium fires the impaler M at 3100, 3250, 3400, 3550 |
| 3390 | first bolt hits the light: 402 |
| 3540 | second bolt: 148, the light dies |

`feature.sh` replaces its five `expect` lines and its `expect_trace` line with these:

```
expect 'kill t_ms=3540 killer="core medium" victim="deep light" weapon=impaler_m'
expect 'hits source="deep light" target="core medium" count=18 damage=588'
expect 'hits source="core medium" target="deep light" count=2 damage=550'
expect 'final agent="deep light" alive=0 armor=0'
expect 'final agent="core medium" alive=1 armor=32'
expect_trace 'event buckler_block 0 1 31 pistol 152957 -311091 60600 1'
```

### Six captures (all `--replay "$scene.ubreplay"`, config `generated/advent/05/config`)

The side eye is today's `feature_wide.track` pose. It is 30 m out from the courtyard's +y end, with the light on the left and the medium on the right. It is the closest eye that holds both agents, 32 m apart; the two tighter eyes tried in the first cut lost them (`FEATURE.md`).

| capture | from–to | HUD | track | shows |
|---|---|---|---|---|
| `side` | 0–300 | `no` | `pose @0 eye 168957,-281091,70000 at 168957,-311091,60500 fov 70`, `speed @0 25` | both facing off; the first round leaves at 200 |
| `light` | 250–1350 | `ego` | `pov @250 0` | the light's first person: the magazine lands on the medium, the reload starts at 1300 |
| `medium` | 1200–2300 | `ego` | `pov @1200 1` | the medium's first person: shield bar empty, armour 6 %, the buckler raised at 1350, the first blocks from 2030 |
| `behind` | 2250–2900 | `no` | `follow @2250 1 eye 1200,-3000,1500 at 0,10000,500 fov 70`, `speed @2250 50` | behind the medium's right shoulder: rounds flaring on the dome, the light firing beyond |
| `fire` | 2850–3150 | `ego` | `pov @2850 1`, `speed @2850 50` | the medium's first person: energy empties, the break at 2940, two hits, the first bolt at 3100 |
| `kill` | 3050–5300 | `killfeed` | the `side` pose `@3050`, `speed @3250 25 ramp 100`, `speed @3600 100 ramp 100` | the side view: both bolts arrive, the light dies at 3540, the kill feed |

Each track file starts with a `#` comment saying what it frames, as today's do.

Lengths by the speed rule (a ramp from a to b over d ms of recording takes d / ((a + b) / 2) ms); each clip is the raw length minus `in_ms` 100:

| capture | raw | clip |
|---|---|---|
| side | 300 / 0.25 = 1200 | 1100 |
| light | 1100 | 1000 |
| medium | 1100 | 1000 |
| behind | 650 / 0.5 = 1300 | 1200 |
| fire | 300 / 0.5 = 600 | 500 |
| kill | 200 + 160 + 1000 + 160 + 1600 = 3120 | 3020 |
| section | | 7820 |

`feature_edit.json` lists the six clips in that order, with hard cuts, `audio` true and `in_ms` 100. Each `out_ms` is the measured raw length (ffprobe of `feature_<capture>_raw.mp4`) floored to 10 ms. The rule values above are the provisional ones.

### Length in the series

- `final/05.mp4` = 8400 + feature + gameplay + shenanigans 5500.
- With the gameplay plan's predicted 6795 that is 28515 ms; with the existing `gameplay_real.mp4` (6283) it is 28003 ms. Both lie inside the runway's 28000–32000.
- If the measured `feature.mp4` is under 7820 ms, extend the `kill` capture's end by the shortfall, rounded up to 10 ms and at most to 5450. Say so in `FEATURE.md`.

### Framing fallbacks (applied after the stills, each named in `FEATURE.md`)

- `behind`: if the medium's body hides the dome, mirror the eye to `-1200,-3000,1500`. If the light is out of frame, raise fov to 80.
- `side`/`kill`: keep the eye. Agents under 90 px tall are known and accepted for this view.

### Stills

`FEATURE.md` lists ffmpeg commands for these frames, as today's does: frame = round(clip ms × 60 / 1000). A slowed capture's frame is measured, not computed (ISSUE 26-12-08-03).

| still | recording ms |
|---|---|
| side, both facing off | 150 |
| light, rounds landing | 900 |
| medium, buckler going up, HUD low | 1450 |
| behind, a block on the dome | 2660 |
| fire, the break | 2940 |
| fire, the first bolt leaves | 3100 |
| kill, the light dies | 3540 |

### Blast radius

- No header or C++ target.
- Files, all in `tools/capture/advent/05/`: `feature.sh`, five new tracks, `feature_kill.track` rewritten, three tracks deleted, `feature_edit.json`, `FEATURE.md` (12 files).
- About 40–60 coder turns, most of them rendering and reading stills.

### Derived data

- None in sim, maps or snapshot.
- The scene's numbers belong to `main`'s kernel (snapshot 85). A sim change stops `feature.sh` at its checks.
- `feature_scene.*`, `feature_*_raw.mp4`, `feature.mp4` and `final/05.mp4` in the main checkout's `generated/advent/05/` are replaced by the renders.
- The branch `feature/advent-videos` keeps the old feature scripts. At the runway's merge-back, `main`'s versions of `tools/capture/advent/05/` win.

## Assembly (orchestrator, after both video-05 plans are merged into `main`)

1. In the main checkout, run `tools/capture/advent/05/feature.sh` and `tools/capture/advent/05/gameplay.sh` (both need a display).
2. Run `python3 tools/capture/advent/assemble.py 05`. Its defaults read the sections from the main checkout's `generated/advent/05/`, where `shenanigans.mp4` and `gameplay_real.mp4` already are, and write `generated/advent/final/05.mp4`.
3. Check its length with `ffprobe`: it must lie in 28.0–32.0 s.

## Acceptance criteria

1. `feature.sh` records the scene exactly as in "The scene" and checks the five digest lines and the trace line above, before any `./play` call. A failed check exits non-zero with `feature: scene: expected '<line>'`.
2. The six captures run with the from–to, HUD and track keys of the table, apart from the fallbacks that `FEATURE.md` names. Every `@` time is a multiple of 10.
3. `feature_wide.track`, `feature_buckler.track` and `feature_pov.track` are deleted, and nothing in the repo still names them (`git grep`).
4. `feature_edit.json` has the six clips in order, each with `in_ms` 100 and `out_ms` its measured raw length floored to 10 ms. `FEATURE.md` gives the measured lengths, and their total is at least 7820 ms (after the `kill` extension if one was needed).
5. `FEATURE.md` describes the scene (agents, keys, timeline, the energy reason for the 200 ms start), the captures, the lengths, the stills commands and the fallbacks used. The header comment of `feature.sh` describes the new scene and captures.
6. `tools/run_tests.sh` stays green.

## Test contract

No public function is added. The tester adds nothing. Do not pin times, eyes or lengths in tests.

## Playtest steps

P-REP-57 "Advent 05 feature redo":
- Watch `generated/advent/05/feature.mp4` at 1080p. Rebuild it with `tools/capture/advent/05/feature.sh` from the main checkout; it needs a display.
- Correct:
  - side: both agents stand still on their roofs, the light on the left and the medium on the right;
  - light: the pistol's rounds land on the medium;
  - medium: the shield bar is empty and the armour bar near empty before the buckler comes up at the start;
  - behind: rounds flare on the dome, with the light beyond it;
  - fire: the energy bar empties, the dome goes, the impaler fires;
  - kill: back in the side view the light drops, and the kill feed shows the impaler M.
- Wrong: an armour or shield bar that reads healthy in the medium's first person; the dome missing in `behind`; the cut to the side view landing before the first bolt leaves.
- Over-corrected: the medium dying to the pistol.

## Sequencing

1. The five new tracks, the rewritten `feature_kill.track` and `feature_edit.json` with the provisional `out_ms` (1200, 1100, 1100, 1300, 600, 3120). Delete the three old tracks.
2. `feature.sh`: the new scene, the checks and the six captures.
3. Run it, measure, set the `out_ms` values, take the stills, and apply the fallbacks a still calls for.
4. `FEATURE.md`.

This plan runs in parallel with `PLAN-advent-05-gameplay-redo.md` (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] No API; the script's checks are listed.
- [x] Numbers from probes `advent05v2-1` to `-4`; lengths recomputed by the speed rule.
- [x] Current state cited from `feature.sh`, `FEATURE.md`, `config.sh`, `camera_track.hpp`, `scene_runner.cpp` (trace format) and `assemble.py` (section paths).
- [x] Probe results with passed sanity lines (`t=750 shield=368` on the branch and on `main`).
- [x] Shot times are multiples of 10 ms; no "with tests"; P-REP-57 is free.
- [x] No dependency edge; no sim change.
- [x] Criteria cover every "In" line.
- [x] Open questions empty.
