# PLAN-advent-19-capper: the capper's grab-speed and grab-clock scenes for video 19

Status: ready
Pair: low
Backlog source: docs/backlog/advent-19-scoring.md (runway `docs/plans/PLAN-RUNWAY-advent-19.md`, piece 6a)
Concept sources: none (role points, grab speed and grab timing are code tables, see the runway's "Facts"; no `guidance/` row or deviation covers them)
Owner of the plan: planner + developer. Coder and reviewer read it; the orchestrator trims it as sections land.

## Goal

The video's showcase, in the capper's own first-person view on `katabatic_ta`, 7v7 with roles:
- a walk over the enemy stand at 30 km/h (+300), a flight at 150 km/h (+600) and one at 250 km/h (+900);
- a VR4 call ("grab 20s") whose audio plays under the lesson's black card, then the same 250 km/h grab at three clock readings, 1 s, 3 s and 5 s before the zero (+2700, +1800, +1350).

Every score step is checked against the scene_replay trace and written to a step file, from which piece 7 times its "+X" callouts (runway decision "+X pop-up").

Draft: "Capp: walks over the flag stand (30kph) ... flies with >100, then flies with >200 and takes the flag ... Then, black screen with vgs VR4 (I'll capture in 20), fade from black to same scenes showing the score multiplier, with different amounts of time on the capture clock (write multiplier to the video overlay "+ Z (X * Y)")"; "Katabatic ta; 7v7 bots; 2 cap, 2 clear, 2 defense, 1 on flag per team".

## Scope

- In, all under `tools/capture/advent/19/`:
  - `scene_lib.sh`: two new functions, `scene19_cap_hud` and `scene19_expect_step`;
  - new `capper.sh`: six scenes, their checks and step files, seven captures and five stills;
  - new `c_pov.track.ubd`;
  - `README.md`: a "Capper" section.
- Out:
  - `lesson.json`, the callout texts and the blackout (piece 7).
  - Offense, defense and on-flag beats (piece 6b).
  - Fire, kills or movement of the other 13 bots. They stand at their posts as set dressing.
  - The timer box's faint text (see Current state). It is the game's HUD look; a later round may change it.
  - Any C++ change.

## Current state

- `tools/capture/advent/19/scene_lib.sh` defines:
  - `scene19_setup SCRIPT`: cds to the root, sources `advent/config.sh`, builds scene_replay and the game, and writes `$scene19_out/config` with `advent_config`;
  - `scene19_run NAME ARGS...`;
  - `scene19_expect_trace`;
  - `scene19_expect_start_z NAME AGENT MIN_MM`;
  - `scene19_capture NAME SCENE TRACK FROM TO HUD` (1536x1080);
  - `scene19_still NAME MS`.

  `boards.sh` is the model script.
- `advent_config` (`tools/capture/advent/config.sh`) writes `ego.hud.cfg`, which is `configs/pov.hud.cfg`'s player layout with some elements blanked. It keeps the crosshair, the speed bars and the minimap, and has no `voice_timers` element. Its line `hud_element_23 = ` is blank (probe 6a-1's config).
- The offense timer box is the HUD element `voice_timers` with `timers=offense`. `configs/default.hud.cfg` line 22 holds it:
  `hud_element_21 = type=voice_timers name=timers_o anchor=top pivot=top-right offset=-8,80 size=220,40 timers=offense bg=#00000070 border=1 team_border=1 team_bg=1 font=13`
- Track key `pov @<ms> <id>` puts the replay camera in agent id's first-person view (`shell/camera_track.hpp`).
- Stand grab points (`rules/match_stats.hpp` 4a+, `rules/role_points.hpp`, `rules/speed_class.hpp`, `rules/grab_timing.hpp`):
  - 300 × `grabSpeedMultiplier(speedClassOf(|v| after the grab tick))` × timing / 100.
  - Speed multiplier: ×1 up to 100 km/h, ×2 above 100, ×3 above 200, ×4 above 300.
  - Timing: 300 % within 2 s of the zero, 200 % within 4 s, 150 % within 6 s, either side, inclusive.
  - VR4 sets the zero to the call's tick + 20 s (`GameServer` `m_grab_calls`); a grab erases it.
- Trace (`scene_replay_run.hpp`):
  - each scene tick opens with a `tick ` line;
  - `score <agent> <score>` is printed for every row on the first tick, afterwards only when a row changes;
  - the world after scene tick k is recording time k × 10 ms.
- `--place` keeps the agent's life and its grab-call zero. Without a `look` at the place time, the view returns to the spec's yaw and pitch.
- **Probe `probes/advent-19-6a-1/`** (BASE `25b1eeb69`; the sanity line passed: the merged `--place` case gave `delta=2700` at tick 1900). The capper was a team-2 light with role capper; the ego was at (0, 0) on team 1.
  - Stands (mm):
    - team 1 F1 = (−312292, −539387, 32000);
    - team 2 F2 = (184221, 209876, 32000).
  - Directions:
    - u = (0.5524, 0.8336) points from F1 toward F2;
    - yaw toward F1 along −u is −123.53°.
  - Ground (`spawnSurfaceHeight`):
    - F1 sits on a flat plateau at 32000. It is flat for at least 10 m in all 8 sampled directions, and along u from −20 m to +15 m.
    - Along u it falls to about 20 m (k 20–50 m), rises to a ridge of 31.7 m at k = 70 m and falls again beyond.
  - Flights, started on the u line 1.0 s of flight back from F1 at the staged speed (d = kmh × 10000 / 36 mm), with yaw −123.53, pitch 0, no input:

    | km/h | start (mm) | h above stand | grab tick | delta | km/h at touch |
    |---|---|---|---|---|---|
    | 150 | (−289276, −504654, 38000) | 6000 | 99 | 600 | 145.2 |
    | 250 | (−273932, −481499, 38000) | 6000 | 103 | 900 | 228.1 |

    - At 150 km/h, h 4000, 6000 and 8000 grab for 600; h 0, 2000, 10000 and 12000 miss.
    - At 250 km/h, h 6000 and 8000 grab for 900. h 4000 lands on the plateau first and grabs at 162 km/h for only 600. The other heights miss.
    - So h = 6000 sits 2000 mm from a failing height on each side, at both speeds.
    - Each grab at h 6000 is at full flight speed, so the body touched nothing before it. The probe's `min_clear` column also counts the landing after the grab, so its 0s carry no information.
  - Walk: the capper on the ground 8 m back on the u line, with `--speed 1=30` and `1:move:f:3000@0`, grabs at tick 78 at 30.0 km/h for 300. Without `move` it stops short and never grabs.
  - Timer capture (`vr4.mp4`, `still_{1000,3000,5000}.png`):
    - VR4 at scene 0; pov of the capper; HUD = `ego.hud.cfg` with the `timers_o` line put in `hud_element_23`.
    - The box (upper centre, about x 540–760, y 80–103 of 1536x1080) reads "bot_light  grab 19s / 17s / 15s" at 1 / 3 / 5 s. The text is faint grey on the sky.
    - The muxed file has an aac audio stream.

## Design

### `scene_lib.sh` additions

- `scene19_cap_hud`:
  - writes `$scene19_out/config/cap.hud.cfg` = `$scene19_out/config/ego.hud.cfg` with the line `hud_element_23 = ` (exactly, nothing after) replaced by `hud_element_23 = ` followed by the `timers_o` element text above (`type=voice_timers name=timers_o anchor=top pivot=top-right offset=-8,80 size=220,40 timers=offense bg=#00000070 border=1 team_border=1 team_bg=1 font=13`);
  - exits 1 with `"SCRIPT: cap.hud.cfg has no voice_timers line"` unless the result has exactly one `type=voice_timers` line;
  - runs after `scene19_setup`.
- `scene19_expect_step NAME AGENT DELTA FROM_MS TO_MS`, the trace-pinned score step:
  - Reads `$scene19_out/NAME.trace`. A line's tick is the number of `tick ` lines before it, minus 1.
  - The first `score AGENT <s>` line sets the base. The step is the first later `score AGENT <s>` line with s ≠ base: its recording ms is 10 × its tick, and its delta is s − base.
  - Passes when the delta equals DELTA and FROM_MS ≤ ms ≤ TO_MS. Then it writes `<ms> <delta>` and a newline to `$scene19_out/NAME.step` and prints `SCRIPT: scene NAME: agent AGENT +<delta> at <ms> ms`.
  - Otherwise it exits 1 with `"SCRIPT: scene NAME: agent AGENT steps <delta> at <ms> ms, expected DELTA in FROM_MS..TO_MS"`, or `"SCRIPT: scene NAME: agent AGENT has no score step"` when there is none.
  - Header comment entries in the existing style for both functions ("defines six functions" becomes eight).

### `c_pov.track.ubd`

```
# Video 19 capper scenes: the capper's (agent 1) first-person view throughout.
pov @0 1
```

### `capper.sh`

`set -euo pipefail`, a header comment in `boards.sh`'s style, `source scene_lib.sh`, `scene19_setup capper`, then `scene19_cap_hud`.
`CAPPER_CHECKS_ONLY=1` stops after the checks and step files.

**The cast**, the same in every scene (`CAST` below, a bash array).
- Team 1 holds F1; team 2 attacks it, and agent 1 is team 2's capper.
- Positions in mm. p = (−0.8336, 0.5524) is u turned left. Ground spawns have no z.

| id | name | team | suit | role | position | where |
|---|---|---|---|---|---|---|
| 0 | Bastion | 1 | heavy | on_flag | (−317294, −536073) | ego (`--spawn-xy`, `--suit`, `--ego-team 1`, `--name`): F1 + 6 m p |
| 1 | Vex | 2 | light | capper | per scene | – |
| 2 | Warden | 1 | medium | defense | (−321723, −539136) | F1 + 8 m p − 5 m u |
| 3 | Sentry | 1 | medium | defense | (−308385, −547974) | F1 − 8 m p − 5 m u |
| 4 | Raid | 1 | medium | offense | (142741, 165384) | F2 − 60 m u + 10 m p |
| 5 | Breach | 1 | medium | offense | (159413, 154336) | F2 − 60 m u − 10 m p |
| 6 | Dart | 1 | light | capper | (128981, 126516) | F2 − 100 m u |
| 7 | Flint | 1 | light | capper | (120645, 132040) | F2 − 100 m u + 10 m p |
| 8 | Wisp | 2 | light | capper | (173173, 193204) | F2 − 20 m u |
| 9 | Maul | 2 | medium | offense | (−302700, −497757) | F1 + 40 m u + 15 m p |
| 10 | Cleave | 2 | medium | offense | (−277692, −514329) | F1 + 40 m u − 15 m p |
| 11 | Keep | 2 | medium | defense | (180314, 218463) | F2 + 8 m p + 5 m u |
| 12 | Bulwark | 2 | medium | defense | (193652, 209625) | F2 − 8 m p + 5 m u |
| 13 | Anvil | 2 | heavy | on_flag | (189223, 206562) | F2 − 6 m p |

- `--agent` strings: `suit=<suit>,team=<t>,x=<x>,y=<y>,name=<name>` (agent 1's per scene below). Agents are in id order, so agent 1's `--agent` comes first.
- Roles: `--role <id>=<role>` for every id 0–13.
- The sides at F1:
  - agents 2 and 3 stand 9.4 m from F1, off the u line (the capper's lane);
  - agents 9 and 10 stand on the slope below the flight line (k = 40 m, ground about 20 m), in view of the approach.
- Every scene: `--map katabatic_ta --mode ctf`, no `--viewer`, no `--do` for any agent but 1.

**Agent 1 and its actions per scene** (yaw −123.53; times scene ms):

| scene | agent 1 `--agent` | staging and actions | `--until` |
|---|---|---|---|
| `c_walk` | `suit=light,team=2,x=-307873,y=-532718,yaw=-123.53,pitch=0,name=Vex` (F1 + 8 m u, ground) | `--speed 1=30`, `--do 1:move:f:3000@0` | 2000 |
| `c_fly150` | `suit=light,team=2,x=-289276,y=-504654,z=38000,yaw=-123.53,pitch=0,name=Vex` | `--speed 1=150`, `--do 1:look:-123.53,-8.19@0` | 2000 |
| `c_fly250` | `suit=light,team=2,x=-273932,y=-481499,z=38000,yaw=-123.53,pitch=0,name=Vex` | `--speed 1=250`, `--do 1:look:-123.53,-4.94@0` | 2000 |
| `c_vr4_x3` | `suit=light,team=2,x=-273932,y=-481499,yaw=-123.53,pitch=0,name=Vex` (ground, on the ridge) | `--voice 1=VR4@0`, `--place 1=-273932,-481499,38000,-123.53,0,250@17970`, `--do 1:look:-123.53,-4.94@17970` | 19700 |
| `c_vr4_x2` | as `c_vr4_x3` | the same with place and look `@15970` | 17700 |
| `c_vr4_x15` | as `c_vr4_x3` | the same with place and look `@13970` | 15700 |

Where the numbers come from:
- Starts, speeds and h = 6000 are probe 6a-1's rows.
- The look pitch puts the view on the stand from the start: −atan(6000 / d), with d = 41667 mm at 150 km/h (−8.19°) and 69444 mm at 250 km/h (−4.94°). The look changes the view only, not the staged velocity, which follows the spec's pitch 0.
- VR4 times:
  - The call is on tick 0, so the zero is tick 2000.
  - A place at tick k flies the probed 250 km/h path and touches at about tick k + 103. The places at 17970, 15970 and 13970 ms touch at about ticks 1900, 1700 and 1500: 1, 3 and 5 s before the zero, for ×3, ×2 and ×1.5.
  - Each lies 1 s inside its timing band (the bands' edges are 2, 4 and 6 s), so a tick or two of drift cannot change the multiplier.

**Checks**, after all six scenes and before any capture. Each `scene19_expect_step` call writes `<scene>.step`.

| scene | check |
|---|---|
| all six | `scene19_expect_start_z <scene> <i> 31000` for i = 0, 2, 3 (the defenders stand on the plateau; spawn height lifts them above 32000) |
| `c_walk` | `scene19_expect_step c_walk 1 300 680 880` (probe: tick 78 → 780 ms) |
| `c_fly150` | `scene19_expect_step c_fly150 1 600 890 1090` (probe: 990 ms) |
| `c_fly250` | `scene19_expect_step c_fly250 1 900 930 1130` (probe: 1030 ms) |
| `c_vr4_x3` | `scene19_expect_trace c_vr4_x3 "voice 1 VR4"`; `scene19_expect_step c_vr4_x3 1 2700 18900 19100` |
| `c_vr4_x2` | `scene19_expect_step c_vr4_x2 1 1800 16900 17100` |
| `c_vr4_x15` | `scene19_expect_step c_vr4_x15 1 1350 14900 15100` |

How the expected deltas are computed:
- 2700 = 300 × 3 (speed) × 300 %; 1800 = 300 × 3 × 200 %; 1350 = 300 × 3 × 150 %.
- Each window is the probed or predicted ms ± 100.

Fallbacks, applied once and written into `capper.sh` and the README:
- `c_fly150`, `c_fly250` or the three VR4 scenes fail their step check: drop the `look` actions from those scenes. The probe ran without them. Then rerun.
- A start-z check fails: move that defender 2 m closer to F1 along its offset. Rerun.
- Anything still failing: stop and report. Do not tune starts or times.

**Captures** (HUD set `cap`, track `c_pov`, recording ms):

| capture | scene | from–to | grab at (video s) |
|---|---|---|---|
| `c_walk` | `c_walk` | 0–1500 | ≈ 0.78 |
| `c_fly150` | `c_fly150` | 0–1600 | ≈ 0.99 |
| `c_fly250` | `c_fly250` | 0–1650 | ≈ 1.03 |
| `c_vr4_call` | `c_vr4_x3` | 0–3000 | – (the call's audio; the lesson blacks the picture) |
| `c_vr4_x3` | `c_vr4_x3` | 17970–19620 | ≈ 1.03 |
| `c_vr4_x2` | `c_vr4_x2` | 15970–17620 | ≈ 1.03 |
| `c_vr4_x15` | `c_vr4_x15` | 13970–15620 | ≈ 1.03 |

- The exact grab time in a capture is the `.step` ms minus the capture's from-ms. Piece 7 reads the step files and does not take the times from this table.

Stills (`scene19_still`, video ms):
- `c_walk 700`;
- `c_fly150 900`;
- `c_fly250 900`;
- `c_vr4_x3 900` (timer row "grab 1s" or "grab 2s", the stand close);
- `c_vr4_call 1000` (timer row "grab 19s").

**README.md**: a "Capper" section after the boards sections, in the same style:
- how to run;
- the cast table;
- the per-scene table;
- the checks;
- the step files and their format;
- the captures with measured raw lengths (ffprobe);
- the stills;
- any fallback that was applied.

### Public API sketch

No C++ API. The script contract is the two `scene_lib.sh` functions above. Their header comment entries are part of the plan:

```bash
# scene19_cap_hud: writes $scene19_out/config/cap.hud.cfg, ego.hud.cfg with its blank
#   hud_element_23 replaced by the offense voice-timer box of configs/default.hud.cfg (timers_o).
#   Exits 1 unless the file then has exactly one type=voice_timers line, printing
#   "SCRIPT: cap.hud.cfg has no voice_timers line". Run after scene19_setup.
#
# scene19_expect_step NAME AGENT DELTA FROM_MS TO_MS: the first change of AGENT's score in
#   $scene19_out/NAME.trace after its first score line: a line's recording ms is 10 x (number of
#   "tick " lines before it - 1). Passes when the change is DELTA and its ms lies in FROM_MS..TO_MS
#   (inclusive): writes "<ms> <delta>" to $scene19_out/NAME.step and prints
#   "SCRIPT: scene NAME: agent AGENT +<delta> at <ms> ms". Otherwise exits 1 with
#   "SCRIPT: scene NAME: agent AGENT steps <delta> at <ms> ms, expected DELTA in FROM_MS..TO_MS",
#   or "SCRIPT: scene NAME: agent AGENT has no score step" when the score never changes.
```

### Blast radius

- No Bazel target changes; 0 dependents. Files: `scene_lib.sh` (edit), `capper.sh`, `c_pov.track.ubd` (new), `README.md` (edit). One directory.
- Run time: six scenes of 14 agents, up to 19.7 s each. The probe's two-agent runs took seconds each, so expect a few minutes. Seven captures, mostly 1.5–3 s each (each capture seeks through the replay to its from-ms).
- About 40–60 coder turns.

### Derived data

None. No game, wire, record or kernel change.
The step files `generated/advent/19/c_*.step` are new derived outputs, regenerated by every `capper.sh` run.

## Acceptance criteria

- `CAPPER_CHECKS_ONLY=1 tools/capture/advent/19/capper.sh` exits 0. Every check in Design passes, and the six `.step` files hold 300, 600, 900, 2700, 1800 and 1350 as their deltas. The README's Capper section records the run's step lines.
- `generated/advent/19/` holds the seven captures (1536x1080, each with an audio stream; ffprobe lengths in the README) and the five stills.
- `boards.sh` still passes with `BOARDS_CHECKS_ONLY=1` (`scene_lib.sh` changed).
- The art critic judges the five stills:
  - first-person view with crosshair and speed bars;
  - the enemy stand with its flag ahead (in `c_walk_700` within a few metres);
  - in `c_vr4_x3_900` and `c_vr4_call_1000` a timer box at the top centre whose row ends in a seconds count.

  The faint timer text is a known look (Scope "Out") and no finding.

## Test contract

No C++ and no Bazel test: the tester has nothing to add. The script's checks are the contract:
- the step deltas are exact (300, 600, 900, 2700, 1800, 1350);
- the step times lie in the windows given;
- the call is in the trace;
- the defenders start on the plateau.

Do not test:
- the cast positions beyond the start-z check;
- the capture files.

## Playtest steps

None. The developer judges the footage in piece 7's render.

## Sequencing

1. `scene_lib.sh`: both functions and their header entries. Run `BOARDS_CHECKS_ONLY=1 tools/capture/advent/19/boards.sh` (must still pass). Commit "Advent 19: scene_lib step check and timer HUD set".
2. `capper.sh` and `c_pov.track.ubd`: scenes and checks. Run `CAPPER_CHECKS_ONLY=1 tools/capture/advent/19/capper.sh`, applying the fallbacks if needed. Commit "Advent 19: capper scenes and checks".
3. Captures and stills (needs a display; run `capper.sh` outside the sandbox), then the README section with measured lengths. Commit "Advent 19: capper captures".

## Open questions

None.

## Out of scope / follow-ups

- Piece 6b (`PLAN-advent-19-roles.md`) reuses this cast and the `cap` HUD set; probe 6a-1 already shows that offense timer rows draw in a replay pov capture, so 6b's first probe question is answered.
- The timer box's faint text on a bright sky could be a HUD contrast issue for players too; the developer decides after the render.

## Ready checklist (planner)

- [x] No C++ API; the script functions' contracts are written out.
- [x] Every number has a source: starts, heights, grab ticks and deltas from probe 6a-1, whose sanity line passed (BASE `25b1eeb69`). The VR4 deltas and timing offsets were recomputed from `rules/grab_timing.hpp` and `role_points.hpp`.
- [x] Every "Current state" claim is cited from code or probe output read for this plan.
- [x] Unprobed: the 14-agent cast (only 2 agents ran in the probe), the look actions and the VR4 place times. They are guarded by the step and start-z checks with stated fallbacks.
- [x] Scene and capture times are multiples of 10 ms.
- [x] No "with tests" in coder steps; each step runs on its own.
- [x] Blast radius: no target.
- [x] Open questions empty.
