# PLAN-pa12-mov-a1: MOV route (a), first pass: dash, hover and step-up as scene expectations

Status: ready
Pair: low (five shell scripts and five BUILD entries given verbatim; no C++, no sim, wire or threading change; every band comes from a probe)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, piece PA-12, route (a), area MOV; per-step routes in `docs/reports/2026-12-11-playtest-triage-tables.md` (MOV table).
Concept sources: none changed. The values checked are the ones PLAYTEST states; `unbound/common/suit/suits.hpp` rows `.energy = 1000 / 2000 / 4000`, `.dash_energy_cost = 600 / 1400 / 3200` are where the dash energy shares come from.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Several MOV steps state numbers that a `scene_trace` run can check every build: dash speeds and costs, up-dash heights, hover endurance and braking, and step-up heights. This pass writes five scene scripts with `# expect:` lines and makes each one a `scene_trace_test`. It then removes the bullets those tests guard from P-MOV-23, P-MOV-30 and P-MOV-33, so a human only judges what stays a judgement.

## Scope

- In:
  - five new scripts under `tools/scene_viewer/scenes/`: `trace_i_level_dash.sh`, `trace_j_up_dash.sh`, `trace_k_hover_drain.sh`, `trace_l_hover_brake.sh`, `trace_m_step_up.sh`;
  - five `scene_trace_test` entries in `tools/scene_viewer/BUILD.bazel`.
- Out:
  - Every other MOV step of the triage's route (a) list, which goes to the next passes: P-MOV-01 hover height, P-MOV-04 pipes, P-MOV-13, P-MOV-16, P-MOV-21, P-MOV-25 bullets 1–3, P-MOV-32, and the partial ones (P-MOV-02, -03, -22, -26).
  - P-MOV-30 (3)–(6); P-MOV-33 bullets 3–5.
  - Any change to C++ or to `scene_expect`'s grammar.
  - ISSUE 26-12-11-87 (the `run_scene_test.sh` guard) is not touched.

## Current state

- `scene_trace` (tools/scene_viewer) checks a script's `# expect:` lines with `--expect <script>`. `--expect-tag <tag>` adds the lines tagged `[<tag>]`; untagged lines always apply (scene_expect.hpp:153). It exits 6 on a failure. Grammar and fields are in `tools/scene_viewer/scene_expect.hpp`: `agent<id>.{x,y,z,vx,vy,vz,armor,energy,hspeed,...}`, `max/min(... during a..b)`, `first(relation during a..b)`, `always/never ... during`, units `mm m m/s %`, and times as multiples of 10 ms.
- `scene_trace_test(name, scene)` (tools/scene_viewer/scene_test.bzl) wraps a script into an `sh_test` through `run_scene_test.sh`. The script must hold a `# expect` line and pass `--expect` (run_scene_test.sh:8,13).
- The template is `tools/scene_viewer/scenes/trace_h_fall_landing.sh`, with its BUILD entry `trace_h_fall_landing_expect_test` (BUILD.bazel:680). It loops over the suits and calls `"$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism`.
- Trace agent ids: the ego is `agent0`; `--agent` adds `agent1`, `agent2`, ... in flag order. Its first record is at 10 ms.
- `--structure box:<x>,<y>,<z>,<hx>,<hy>,<hz>` takes the centre and half extents in mm (scene_script.hpp:82).
- A dash needs a held direction on its tick (scene_script.hpp:185). `jet` alone holds a hover; `thrust_z:u` points the dash up.
- The `trace_i` to `trace_m` file names are free (`ls tools/scene_viewer/scenes`).

### Probes

Both probes ran the scripts' exact `--do`/`--structure` arguments through `scene_trace` with no source change:
- `probes/pa12-mov-1/` (BASE `e92f942`). Sanity: `trace_h_fall_landing_expect_test` passes.
- `probes/pa12-mov-2/` (BASE `e92f942`). Sanity: the light's energy after one dash is 405, the same in both rounds.

| Scene | Light | Medium | Heavy | Step's statement |
|---|---|---|---|---|
| level dash, peak horizontal speed (t=510) | 11.17 m/s | 17.02 m/s | 32.73 m/s | 10.5 / 16 / 32 m/s |
| energy after the dash / full | 405/1000 = 40.5 % | 607/2000 = 30.4 % | 810/4000 = 20.3 % | 40 / 30 / 20 % |
| second dash 200 ms later | refused (energy unchanged) | refused | refused | refused for every suit |
| up-dash from hover, rise above the dash point | 2.96 m | 4.59 m | 13.48 m | about 3 / 5 / over 10 m |
| hover from rest, first energy 0 | 1990 ms | 2660 ms | 4550 ms | about 2 / 2.6 / 4.5 s |
| hover, z until empty | 20000 mm, flat | flat | flat | hangs still |
| hover brake after run and jump: hspeed at jet start (1000) / at 1100 | 8.33 / 6.40 m/s | 8.33 / 7.10 m/s | 8.33 / 7.34 m/s | no jolt to a dead stop |
| hover brake, first 100 ms row below 0.5 m/s | 1800 | 1900 | 2000 | stop over one or two seconds |
| hover brake, minimum vx | 0 (never reverses) | 0 | 0 | no overshoot and swing back |
| hover brake, z while energy lasts | flat at 1277 mm | flat at 1687 | flat at 1981 | no sink while braking |
| step-up 0.10 m and 0.15 m box, top z | 100 / 150 mm, hspeed 8.33 m/s throughout | same | same | rises onto it, keeps its speed |
| step-up 0.30 m and 0.50 m box, stop x | 2200 / 2200 mm | 2042 / 2000 mm | 1926 / 1829 mm (box face at 2500) | stops like a wall |
| step-up 0.30 m and 0.50 m box, max z | 0 | 0 | 0 | not thrown upward |

**Bands.**
- A band is the step's stated value ±15 % where the step says "about" for a speed or height, and ±10 % for the hover times. A bare relation is used where the step states a relation.
- Every probed value lies inside its band. The tightest margins are the light's hover time (1990 ms in [1800, 2200]) and the light's up-dash (2.96 m in [2.4 m, 3.6 m]).
- The scenes are deterministic (`--verify-determinism`), so a band is not a tolerance for noise. It is the step's "about", and a future tuning change that moves a value out of it re-opens the human question.

## Design

### Rule for the coder when an expectation fails

The scripts below are verbatim and probe-checked. If a `scene_trace_test` fails on the coder's tree, the cause is a change on main since `e92f942`, not the script. Do not widen a band or change an argument. Stop, report the failing line and scene_trace's output in the hand-off, and leave that script out of the commit. The orchestrator then keeps the matching PLAYTEST bullets.

### Files

Every script has the header and body shape of `trace_h_fall_landing.sh`:
- the copyright line;
- the prose comment;
- the `# expect` lines;
- "Run `bazel build //tools/scene_viewer` first; ...";
- `set -euo pipefail`, then the `scene=`/`trace=` lines exactly as in trace_h;
- the loop.

Only the parts that differ are given below. The `scene=` and `trace=` block is copied verbatim from trace_h, lines `set -euo pipefail` through `trace="${SCENE_TRACE:-...}"`.

**`tools/scene_viewer/scenes/trace_i_level_dash.sh`**
```
# Level dash from a standstill (scene_trace, flat map, each suit at full energy): the forward key
# is held on the dash tick only (500 ms); a second dash 200 ms later. Correct: the speed jumps at
# once to about 10.5 m/s light, 16 m/s medium, 32 m/s heavy; the dash leaves about 40 / 30 / 20 %
# of the energy; the second dash is refused (no energy spent). Wrong: a light gets two dashes.
# expect[light]: max(agent0.hspeed during 500..600) in [8.9m/s, 12.1m/s]
# expect[light]: agent0.energy@600 / agent0.energy@start in [35%, 45%]
# expect[medium]: max(agent0.hspeed during 500..600) in [13.6m/s, 18.4m/s]
# expect[medium]: agent0.energy@600 / agent0.energy@start in [25%, 35%]
# expect[heavy]: max(agent0.hspeed during 500..600) in [27.2m/s, 36.8m/s]
# expect[heavy]: agent0.energy@600 / agent0.energy@start in [15%, 25%]
# expect: agent0.energy@800 == agent0.energy@600
...
for suit in light medium heavy; do
    args=(--map flat --suit "$suit" --until 1500 --do "move:f:10@500,dash@500,move:f:10@700,dash@700")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --expect-tag "$suit" --verify-determinism
done
```

**`tools/scene_viewer/scenes/trace_j_up_dash.sh`**
```
# Upward dash from a hover (scene_trace, flat map, each suit): spawned 20 m up, hovering on jet
# alone, at 300 ms a dash straight up (up held on the dash tick), jet released. Correct: the suit
# rises roughly 3 m (light), 5 m (medium) and over 10 m (heavy) above the dash point before
# falling. Wrong: the heavy barely moves.
# expect[light]: max(agent0.z during 300..4000) - agent0.z@300 in [2.4m, 3.6m]
# expect[medium]: max(agent0.z during 300..4000) - agent0.z@300 in [4m, 6m]
# expect[heavy]: max(agent0.z during 300..4000) - agent0.z@300 > 10m
...
for suit in light medium heavy; do
    args=(--map flat --suit "$suit" --spawn-xy 0,0,20000 --until 4000 --do "jet:300@0,thrust_z:u:20@290,dash@300")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --expect-tag "$suit" --verify-determinism
done
```

**`tools/scene_viewer/scenes/trace_k_hover_drain.sh`**
```
# Hover endurance (scene_trace, flat map, each suit): spawned 20 m up at rest, jet alone held.
# Correct: the suit hangs still until its energy is empty after about 2 s (light), 2.6 s (medium)
# and 4.5 s (heavy), then falls. Wrong: it sinks while energy lasts, or never empties.
# expect[light]: first(agent0.energy <= 0 during start..end) in [1800, 2200]
# expect[medium]: first(agent0.energy <= 0 during start..end) in [2340, 2860]
# expect[heavy]: first(agent0.energy <= 0 during start..end) in [4050, 4950]
# expect: always agent0.z in [19.9m, 20.1m] during 100..1700
# expect: agent0.z@end < 19m
...
for suit in light medium heavy; do
    args=(--map flat --suit "$suit" --spawn-xy 0,0,20000 --until 7000 --do "jet:7000@0")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --expect-tag "$suit" --verify-determinism
done
```

**`tools/scene_viewer/scenes/trace_l_hover_brake.sh`**
```
# Hover brake from a run (scene_trace, flat map, each suit): run forward (+x) for 1 s, jump at
# 1000 ms and from then hold jet alone, no direction. Correct: no jolt (most of the run speed is
# still there 100 ms later), the suit slows smoothly to a stop within two seconds, never swings
# back, and does not sink while its energy lasts. Wrong: a dead stop at once, drifting on, a sink.
# Over-corrected: an overshoot that swings back.
# expect: agent0.hspeed@1100 > 0.5 * agent0.hspeed@1000
# expect: first(agent0.hspeed < 0.5m/s during 1100..end) in [1500, 3000]
# expect: never agent0.vx < -100mm/s during 1000..end
# expect: always agent0.vz > -0.2m/s during 2400..2700
...
for suit in light medium heavy; do
    args=(--map flat --suit "$suit" --until 6000 --do "move:f:1000@0,jump@1000,jet:5000@1000")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism
done
```

**`tools/scene_viewer/scenes/trace_m_step_up.sh`**
```
# Step-up (scene_trace, flat map, each suit): four agents run +x in parallel lanes at a box whose
# near face is at x = 2.5 m; box tops 0.10 m (agent0), 0.15 m (agent1), 0.30 m (agent2), 0.50 m
# (agent3). Correct: onto the two low boxes without a hop and without losing speed; the two high
# boxes stop the runner like a wall, with no lift. Wrong: a hop or a stop at a low box; thrown up
# or through a high one.
# expect: max(agent0.z during 300..600) in [90mm, 120mm]
# expect: max(agent1.z during 300..600) in [140mm, 170mm]
# expect: min(agent0.hspeed during 400..1000) >= 0.95 * max(agent0.hspeed during 300..390)
# expect: min(agent1.hspeed during 400..1000) >= 0.95 * max(agent1.hspeed during 300..390)
# expect: max(agent2.x during start..end) < 2500mm
# expect: max(agent3.x during start..end) < 2500mm
# expect: max(agent2.z during start..end) < 20mm
# expect: max(agent3.z during start..end) < 20mm
...
for suit in light medium heavy; do
    args=(--map flat --suit "$suit" --until 4000
        --structure box:3000,0,50,500,1500,50 --structure box:3000,6000,75,500,1500,75
        --structure box:3000,12000,150,500,1500,150 --structure box:3000,18000,250,500,1500,250
        --agent "x=0,y=6000,suit=$suit" --agent "x=0,y=12000,suit=$suit" --agent "x=0,y=18000,suit=$suit"
        --do "move:f:4000@0,1:move:f:4000@0,2:move:f:4000@0,3:move:f:4000@0")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism
done
```

In each file, the `...` above stands for the trace_h block (the "Run `bazel build ...` first" comment line through the `trace=` line).

The scripts are executable (`chmod +x`, like the existing scenes).

**`tools/scene_viewer/BUILD.bazel`**: after the existing `scene_trace_test` entries (line ~695), add one entry per script in the existing form:
```
scene_trace_test(
    name = "trace_i_level_dash_expect_test",
    scene = "scenes/trace_i_level_dash.sh",
)
```
Likewise for `trace_j_up_dash`, `trace_k_hover_drain`, `trace_l_hover_brake` and `trace_m_step_up`.

### Numbers (sources)

- Dash bands: P-MOV-23's 10.5 / 16 / 32 m/s ±15 %.
- Energy bands: P-MOV-23's 40 / 30 / 20 % ±5 points, which equal `1 - dash_energy_cost / energy` of suits.hpp (0.4 / 0.3 / 0.2).
- Up-dash bands: P-MOV-23's "roughly 3 / 5 / over 10 m" (light and medium ±20 %, heavy `> 10m`).
- Hover times: P-MOV-33's 2 / 2.6 / 4.5 s ±10 %.
- Brake: P-MOV-33 bullet 1. "one or two seconds" gives the stop below 0.5 m/s within [1500, 3000] ms, i.e. 0.5–2 s after jet start. "no jolt" means more than half the speed left after 100 ms; "no sink" uses a −0.2 m/s floor on vz.
- Step-up: P-MOV-30 (1)/(2) with box tops 0.10 / 0.15 / 0.30 / 0.50 m. The speed floor is 95 % of the approach speed; the face is at 2500 mm.

### Blast radius

- `tools/scene_viewer/BUILD.bazel` gets five new `sh_test`s. No library changes, so nothing rebuilds beyond the already built `scene_trace`.
- Size: 6 files, 1 module, about 15–25 coder turns.

### Derived data

None: no kernel, snapshot, map or layout change. The scenes read the kernel; a later tuning plan that moves a value out of a band fails these tests on purpose. Such a plan must restate the PLAYTEST value and the band together.

## Acceptance criteria

1. The five scripts exist with the `# expect` lines and arguments of this plan, character for character, plus the trace_h block.
2. `tools/scene_viewer/BUILD.bazel` holds the five `scene_trace_test` entries.
3. `bazel test //tools/scene_viewer:trace_i_level_dash_expect_test //tools/scene_viewer:trace_j_up_dash_expect_test //tools/scene_viewer:trace_k_hover_drain_expect_test //tools/scene_viewer:trace_l_hover_brake_expect_test //tools/scene_viewer:trace_m_step_up_expect_test` passes. A script left out under the failure rule is named in the commit message.
4. `tools/run_tests.sh` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

The tests are the five `scene_trace_test` targets themselves; the tester has nothing to add beyond running them. Do not add unit tests.

## Playtest steps

Superseded parts. The orchestrator edits PLAYTEST.md at merge; each change below applies only if its script landed.

- **P-MOV-23**, bullet 1 (trace_i):
  - Delete: "the speed readout jumps at once to about 10.5 m/s (38 km/h) light, 16 m/s (59 km/h) medium, 32 m/s (116 km/h) heavy. Energy bar after one dash: light about 40 %, medium about 30 %, heavy about 20 %. A second dash right away is refused for every suit."
  - Keep, as: "Level dash (double-tap jet + forward) from a standstill, each suit: the bar shows one dash mark (light at 60 %, medium 70 %, heavy 80 %). Wrong: two marks on the light bar."
- **P-MOV-23**, bullet 2 (trace_j):
  - Delete: "every suit clearly rises, roughly 3 m (light), 5 m (medium) and over 10 m (heavy) above the hover before falling" and "Wrong: heavy barely moves."
  - Keep, as: "Hovering, double-tap jet with no direction (straight up): HUD shows " OC" after the dash. Over: an upward dash out-climbs a full jet burst and becomes the default way to gain height (note the suit; the knob is `k_dash_gravity_loss_share` in `unbound/kinematics/suit.hpp`)."
  - Bullets 3 and 4 stay.
- **P-MOV-33** (trace_k, trace_l):
  - Delete items 1 and 2.
  - Items 3–5 stay, renumbered 1–3.
  - The last line becomes "Judge the hover times (about 2 s light, 2.6 s medium, 4.5 s heavy, checked by `trace_k_hover_drain.sh`) and the nearly free climb decay of 3 for ISSUE 26-12-11-58."
- **P-MOV-30** (trace_m):
  - In (1), delete "the body rises onto it without a hop and keeps its speed" and "wrong: a hop, launch or getting stuck". Keep "Run onto a 0.1 m and a 0.15 m box: the view eases up (P-MOV-31)".
  - In (2), delete "it stops like a wall; wrong: thrown upward". Keep "Run into a 0.3 m and a 0.5 m box at a glancing angle: over-corrected is sliding along it far more than along a tall wall."
  - (3)–(6) stay.

No new steps.

## Sequencing

1. The five scripts and their BUILD entries, in one commit. They are independent of each other; a script dropped under the failure rule leaves the rest green.

Disjoint from PLAN-loopback-harness (`tests/`), so the two run in parallel. No snapshot format bump and no kernel hash re-pin in either plan.

## Out of scope / follow-ups

- MOV route (a) pass 2: P-MOV-01 hover height, P-MOV-04 pipes (rolling_hills), P-MOV-13 lock and jump (skatepark), P-MOV-16 heavy open slope, P-MOV-21 steep hill (skatepark coordinates in the step), P-MOV-25 bullets 1–3 (wall and body crash at speed), P-MOV-32 tunnel-mouth edge. Then the partials P-MOV-02, -03, -22, -26.
- WPN and map-traversal route (a) passes, and the PA-2 leftovers: a scene where an agent steps onto an already armed mine (P-WPN-02), and a kill-time band on `trace_g_aim_lead` (P-REP-19).

## Open questions

None.

## Ready checklist (planner)

- [x] No public C++ API; the scripts are given verbatim.
- [x] Every band has a source (the step's number), and the probed value of every scene is inside it (table above).
- [x] Current-state claims cited from scene_expect.hpp, scene_test.bzl, run_scene_test.sh, trace_h and scene_script.hpp.
- [x] Manoeuvres probed: `probes/pa12-mov-1/`, `probes/pa12-mov-2/` (BASE `e92f942`), sanity lines passed.
- [x] Playtest changes name exactly the bullets the scripts cover; no new steps.
- [x] Scene times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No dependency edge added.
- [x] Blast radius: one BUILD file, five tests.
- [x] Simulation invariants untouched.
- [x] Open questions empty.
