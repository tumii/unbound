# PLAN-pa12-mov-a2: MOV route (a), second pass: the corner-hill fall line and lock, and the wall lock by look direction

Status: ready
Pair: low (three shell scripts and three BUILD entries given verbatim; no C++, no sim, wire or threading change; every expectation comes from a probe)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, piece PA-12, route (a), area MOV; triage rows P-MOV-21 "(a) scene_trace look/ski/attach actions on ubd_skatepark: fall line, no clamp, lock holds once formed" and P-MOV-13 "(a)+(e) Lock on contact / no lock looking at wall". Pass 1 was PLAN-pa12-mov-a1 (merged).
Concept sources: none changed.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

This pass guards three more MOV checks every build:
- a suit skiing off the skatepark's corner hill follows the fall line without swinging or clamping, whatever way it looks;
- a lock on the hill's flank holds through a look down and a look up, and lets go on release;
- a wall lock forms looking along the wall, never looking straight at it, and forms once the suit turns along it.

The matching PLAYTEST bullets are then deleted.

## Scope

- In:
  - three new scripts under `tools/scene_viewer/scenes/`: `trace_n_hill_fall_line.sh`, `trace_o_hill_lock.sh`, `trace_p_wall_lock_look.sh`;
  - three `scene_trace_test` entries in `tools/scene_viewer/BUILD.bazel`.
- Out:
  - P-MOV-21 bullets 3 and 5;
  - P-MOV-13 bullets 3 and 4 (the jump leaves the wall, a keymap re-arm rule the scene bypasses; the low frame rate; the tutorial);
  - the stale lock-start times in `ski_board_b_wall_lock.sh`'s header (a follow-up below);
  - the reviewer's pass-1 leftovers (P-MOV-30 at walk and skiing in, P-MOV-33 braking from a ski): the scene grammar has no walk key, and the ski-in needs a slope setup. Both go to a later pass.

## Current state

- Same tooling as pass 1: `scene_trace --expect <script> [--expect-tag <tag>]`. Untagged lines always apply (tools/scene_viewer/scene_expect.hpp:153). `scene_trace_test` is in tools/scene_viewer/scene_test.bzl, and the template script is `tools/scene_viewer/scenes/trace_h_fall_landing.sh`. The pass-1 scripts `trace_i` to `trace_m` are on main.
- Trace agent fields include `skiing` and `ski_locked` (0/1) (scene_expect.hpp, agent subject).
- The corner hill (maps/ubd_skatepark_source/gen_skatepark.py: `HILL_CENTER = (234.0, 294.0)`, `HILL_HEIGHT_M = 225.0`, `HILL_OUTER_M = 93.0`, `HILL_SKIRT_M = 60.0`) has a plateau out to about 33 m from the centre and a skirt down to 93 m. A spawn with `--spawn-xy x,y` and no z stands on the surface.
- In the game, ski + forward engages the lock (`attach_with_ski`, src/unbound/input/keymap.hpp:91). A scene drives `PlayerInputState` without the key mapper, so the scripts hold `attach` explicitly with `ski` and `move:f`, as `ski_board_e_lock_steer.sh` does.
- `--box <d>` with `--box-yaw 90` puts a 2 m box ahead along +x with its face toward the suit. `look:90,0` looks along +y, along the face. The per-suit distances and jet times are those of `ski_board_b_wall_lock.sh` (light 1500/150, medium 1700/250, heavy 1900/350).
- The `trace_n`, `trace_o` and `trace_p` names are free.

### Probe

`probes/pa12-mov-3/` (BASE `f66bbbe`) ran these scripts' exact arguments. The sanity line reproduces `ski_board_b_wall_lock.sh`'s lock, held to 2000 ms for every suit. It starts at 180 / 300 / 410 ms, earlier than that script's prose "about 200 / 400 / 600 ms". The prose is stale; the expectations below use no start time.

| Run | Result |
|---|---|
| hill, ski only, look west and look north (light, heavy) | The two looks give the same path. Start (198.0, 283.0, 223.0) m; z falls monotonic to 74.2 m at about 6.5 s; y stays in 267.3–283.0 m; never locked. Speed (3D) at 6000 ms about 45 m/s, horizontal peak 45.2 (light) / 47.6 (heavy) m/s at the foot. |
| hill lock, ski+attach+forward looking north on the flank at (180, 283) m, look down the face at 1500, up at the plateau at 2200, release at 3000 (light, heavy) | ski_locked 1 from 10 to 3000 ms; z 182.80–182.83 m throughout; 0 from 3250 ms; z 142.5 m at 6000 ms. |
| wall, look along (+y) | locked from 180 / 300 / 410 ms to 2000 ms (light / medium / heavy) |
| wall, look at the face (+x) | never locked (every suit) |
| wall, look at the face, hover on jet, turn along at 1000 ms | never locked before 1000; locked from 1010 ms (every suit); it leaves again at 1430–1780 ms with forward and jet held (not checked) |

## Design

Same rule as pass 1. If a `scene_trace_test` fails on the coder's tree, the cause is a change on main since `f66bbbe`. Do not widen an expectation or change an argument. Report the failing line and the output, and leave that script out of the commit.

Each script has trace_h's shape: the copyright line, the prose, the `# expect` lines, then the trace_h block. That block runs from the "Run `bazel build //tools/scene_viewer` first" comment line to the `trace=` line, verbatim, written `...` below. The loops follow. The scripts are executable.

**`tools/scene_viewer/scenes/trace_n_hill_fall_line.sh`**
```
# Fall line on the skatepark's corner hill (scene_trace, `--map ubd_skatepark`, light then heavy):
# the suit stands on the hill's west flank just below the plateau, at (198 m, 283 m), holds ski only
# and looks west (down the face), then in a second run north (along the face). Correct, for both
# looks: it skis straight down the face to the foot, gaining speed, with no swing north or south
# and no clamp. Wrong: it swings sideways and hangs on the face, or slows on it.
# expect: never agent0.ski_locked == 1 during start..end
# expect: agent0.z@2000 < agent0.z@1000
# expect: agent0.z@4000 < agent0.z@3000
# expect: agent0.z@6000 < agent0.z@5000
# expect: min(agent0.z during start..end) < 80m
# expect: always agent0.y in [260m, 285m] during start..end
# expect: agent0.speed@6000 > 30m/s
...
for suit in light heavy; do
    for look in 180 90; do
        args=(--map ubd_skatepark --suit "$suit" --spawn-xy 198000,283000 --until 8000
            --do "look:${look},0@0,ski:8000@0")
        "$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism
    done
done
```

**`tools/scene_viewer/scenes/trace_o_hill_lock.sh`**
```
# A lock on the corner hill's flank (scene_trace, `--map ubd_skatepark`, light then heavy): on the
# west flank at (180 m, 283 m), holding ski, forward and attach (ski + W in the game) and looking
# north along the face, the suit locks and rides level; it looks down the face at 1500 ms and up
# at the plateau at 2200 ms with forward still held, and releases forward at 3000 ms. Correct: the
# lock holds at one height through both looks; after the release it drops off the lock and skis
# down. Wrong: the lock drops when it looks away.
# expect: always agent0.ski_locked == 1 during 100..3000
# expect: always agent0.z in [182m, 183.5m] during 100..3000
# expect: never agent0.ski_locked == 1 during 3250..end
# expect: agent0.z@6000 < agent0.z@3000 - 20m
...
for suit in light heavy; do
    args=(--map ubd_skatepark --suit "$suit" --spawn-xy 180000,283000 --until 6000
        --do "look:90,0@0,ski:6000@0,attach:3000@0,move:f:3000@0,look:180,-30@1500,look:0,30@2200")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism
done
```

**`tools/scene_viewer/scenes/trace_p_wall_lock_look.sh`**
```
# Wall lock by look direction (scene_trace, flat map, each suit): the 2 m box and jet hop of
# ski_board_b_wall_lock.sh, ski and attach held. Looking along the face (+y): it locks and holds.
# Looking straight at the face (+x): it never locks. Looking at the face while hovering on jet
# beside it, then turning along it at 1000 ms with forward held: no lock before the turn, a lock
# right after it. Wrong: a lock while looking at the wall, or none looking along it.
# expect[along]: ever agent0.ski_locked == 1 during start..1000
# expect[along]: always agent0.ski_locked == 1 during 1000..2000
# expect[at]: never agent0.ski_locked == 1 during start..end
# expect[turn]: never agent0.ski_locked == 1 during start..990
# expect[turn]: ever agent0.ski_locked == 1 during 1000..1100
...
for suit in light medium heavy; do
    case "$suit" in
        light) box=1500 jet=150 hold=400 ;;
        medium) box=1700 jet=250 hold=500 ;;
        heavy) box=1900 jet=350 hold=600 ;;
    esac
    hop="move:f:60@0,ski:2000@0,attach:2000@0,jet:${jet}@0,thrust_z:u:${jet}@0,move:f:1600@${hold}"
    base=(--map flat --suit "$suit" --box "$box" --box-yaw 90)
    "$trace" --out /dev/null "${base[@]}" --until 2000 --do "look:90,0@0,${hop}" \
        --expect "$scene" --expect-tag along --verify-determinism
    "$trace" --out /dev/null "${base[@]}" --until 2000 --do "look:0,0@0,${hop}" \
        --expect "$scene" --expect-tag at --verify-determinism
    "$trace" --out /dev/null "${base[@]}" --until 2500 \
        --do "look:0,0@0,look:90,0@1000,move:f:60@0,ski:2500@0,attach:2500@0,jet:2500@0,thrust_z:u:${jet}@0,move:f:1500@1000" \
        --expect "$scene" --expect-tag turn --verify-determinism
done
```
The three `--do` strings are the probe's `walla`, `wallx` and `wallt` actions character for character. `${hop}` expands to the same text as the probe's.

**`tools/scene_viewer/BUILD.bazel`**: after the pass-1 entries, add the following, each in the existing form `scene_trace_test(name = "<stem>_expect_test", scene = "scenes/<stem>.sh")`:
- `trace_n_hill_fall_line_expect_test`
- `trace_o_hill_lock_expect_test`
- `trace_p_wall_lock_look_expect_test`

### Numbers (sources)

- Fall line: P-MOV-21 bullets 1–2.
  - "straight down ... gaining speed": z falls between each pair of samples, and the speed at 6000 ms is over 30 m/s (probed about 45).
  - "runs out at its foot": min z under 80 m (probed 74.2).
  - "no swing north or south": y stays in [260 m, 285 m]. The probed 267.3–283.0 m includes the fall line's own southward lean, since the hill centre is at y 294, north of the start. The band leaves 7 m south and 2 m north.
  - "no clamp": never locked.
- Lock: P-MOV-21 bullet 4.
  - "lock and ride level": locked and z within [182 m, 183.5 m] (probed 182.80–182.83) through both looks.
  - "release W: you drop off and ski down": unlocked from 3250 ms on, and 20 m lower by 6000 ms (probed 40 m).
- Wall: P-MOV-13 bullet 1.
  - "lock looking along": the lock forms within the first second and holds to 2000 ms.
  - "looking straight at the wall: no lock until you turn along it": never locked looking at the face; with the turn, not before 990 ms, then within 100 ms (probed 1010).

### Blast radius

- `tools/scene_viewer/BUILD.bazel`: three new `sh_test`s; nothing else rebuilds.
- Size: 4 files, 1 module, about 10–20 coder turns.

### Derived data

None.

## Acceptance criteria

1. The three scripts exist with this plan's `# expect` lines and arguments, character for character, plus the trace_h block.
2. `tools/scene_viewer/BUILD.bazel` holds the three entries.
3. `bazel test //tools/scene_viewer:trace_n_hill_fall_line_expect_test //tools/scene_viewer:trace_o_hill_lock_expect_test //tools/scene_viewer:trace_p_wall_lock_look_expect_test` passes. A script left out under the failure rule is named in the commit message.
4. `tools/run_tests.sh` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

The three `scene_trace_test` targets are the tests; nothing to add.

## Playtest steps

Superseded parts. The orchestrator edits PLAYTEST.md at merge, each only if its script landed.

- **P-MOV-21** (trace_n, trace_o):
  - Delete bullet 1 ("Hold Space only ... Wrong: you swing north or south and hang on the face, or you slow on it.").
  - Delete bullet 2 ("Repeat looking north ... no clamp.").
  - Delete bullet 4 ("On the flank, hold Space + W ... or it does not form while looking along.").
  - Bullets 3 and 5 stay. The step's setup line stays: bullet 3 uses it.
- **P-MOV-13** (trace_p), bullet 1:
  - Replace it with "Fly at a wall with ski and W held, looking along it: the lock forms on contact without re-pressing a key (Wrong: nothing until you re-press)."
  - The look-direction rule is checked by trace_p. The re-press part is the key mapper's, which the scene bypasses, so it stays human.
  - Bullets 2–4 stay.

No new steps.

## Sequencing

1. The three scripts and their BUILD entries, one commit. Each script is independent; one left out under the failure rule leaves the rest green.

Disjoint from PLAN-loopback-harness (`tests/`). No snapshot bump, no kernel hash re-pin.

## Out of scope / follow-ups

- `ski_board_b_wall_lock.sh`'s header states lock starts of about 200 / 400 / 600 ms. The trace on `f66bbbe` locks at 180 / 300 / 410 ms. This is a comment-only correction for the orchestrator or a nit issue.
- MOV route (a) pass 3:
  - P-MOV-01 hover height, P-MOV-04 pipes, P-MOV-16 heavy open slope;
  - P-MOV-25 bullets 1–3 (crashes at speed: needs a run-up setup);
  - P-MOV-32 tunnel-mouth edge;
  - P-MOV-21 bullet 3 (ski up the flank at speed, needs a run-up);
  - pass 1's leftovers: P-MOV-30 at walk and skiing in, P-MOV-33 braking from a ski. A walk needs a scene grammar action; that is a small `scene_script` plan of its own.

## Open questions

None.

## Ready checklist (planner)

- [x] No C++ API; the scripts are verbatim.
- [x] Every expectation has its step source and a probed value inside it (table above).
- [x] Current-state claims cited (scene_expect.hpp, gen_skatepark.py, keymap.hpp, ski_board_b/e).
- [x] Manoeuvres probed: `probes/pa12-mov-3/` (BASE `f66bbbe`). The sanity lock reproduced; its start times differ from stale prose, which is noted and not used.
- [x] Playtest changes name the bullets exactly; no new steps.
- [x] Scene times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No dependency edge; blast radius one BUILD file.
- [x] Open questions empty.
