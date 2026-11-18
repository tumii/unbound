# PLAN-pack-tuck-carve: the upper mains fire at every flight lean

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (thrusters shall be able to fire in most situations), through ISSUE 26-11-17-09; the developer put it in scope on 2026-11-18.
Concept sources: none (no guidance row describes the pack or the firing table; no deviation file touches them).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Flying forward fast, the medium's and the heavy's two upper main thrusters go dark above 12.5 degrees of lean, because the pack is only cut clear along directions the legs leave free at rest, and the forward-tilted directions are free only once the legs are seated. The pack is now also cut along the directions the seated legs free, so every main fires straight down at every flight lean.

## Scope

- In:
  - The seated-legs body (`thrusterTuckedBody` and its constants) moves into a leaf of its own, below the pack.
  - `packBodyOutsideMm` cuts, for every chest orb, the cells its flame clears at rest or at some tuck step.
  - The 12.5 degree exception goes: `k_flight_tuck_gain`'s Doxygen, `buildThrusterClearance(suit, tuck_step, length)`'s Doxygen, `flight_tuck_smoke_test.cc`, ISSUE 26-11-17-09 and its code link.
- Out (non-goals and follow-ups):
  - `suitExhaustRays` (the rest columns that carve armour, seat form, ridge, mounts and wings): unchanged. The new directions pass through the legs at rest and must not carve them.
  - The cowl boxes, the spine, the tuck gain, the table grid, `exhaustClearsPack`: unchanged.
  - Foot orbs (they move with the tuck; the pack test reads their rest centres today): unchanged.
  - No behaviour change in `thrusterTuckedBody`, `thrusterTuckStep` or the constants; they only move.

## Current state

Read at `a0d2104`; the probe ran on `7b06078`.

- `src/unbound/animation/pack_shell.cpp` (`:pack_shell`): `buildModel` gives every chest orb its allowed jets as cut rays, then `blockedOpenRays(suit, index, model, rays)` adds, per orb of any bone, every cell representative that is open (`thrusterCellOpen`), whose flame clears `suitBody(suit)` (`flameObstaclePart`) and that the jets-only pack blocks. `packBodyOutsideMm`'s Doxygen in `pack_shell.hpp` states exactly this ("along which the orb clears the body ...").
- `src/unbound/animation/thruster_firing.{hpp,cpp}` (`:thruster_firing`, depends on `:pack_shell`): `k_thruster_tuck_step` (5 degrees), `k_thruster_tuck_steps` (9), `ThrusterTuckedBody`, `thrusterTuckedBody(suit, phi)`, `thrusterTuckStep(phi)`, `buildThrusterClearance(suit, tuck_step, length)` (tucked parts and pods for the body test, the rest pack at every step: "a cell the rest pack blocks stays blocked at every tuck"). `thrusterTuckedBody` reads only `suitBody` and `suitThrusters`.
- `src/unbound/animation/body_motion_drive.hpp`: `k_flight_tuck_gain`'s Doxygen carries the exception and `\todo ISSUE 26-11-17-09`.
- `src/unbound/app/flight_tuck_smoke_test.cc`: `promisedDown` limits `k_main_upper` to 12.5 degrees.
- Users of the tuck names outside `thruster_firing`: `render/entity_effects.{hpp,cpp}`, `render/renderer3d_impl.cpp`, `render/entity_effects_test.cc`, `app/flight_tuck_smoke_test.cc`, `animation/thruster_firing_test.cc`; all include `thruster_firing.hpp`.
- `packBodyOutsideMm` is read by `render/pack_ridge.cpp` (the drawn pack), `animation/pack_wings.cpp` and `exhaustClearsPack`.
- STATUS ("the medium's and heavy's upper mains stay dark straight down above 12.5 degrees of lean (ISSUE 26-11-17-09)") and PLAYTEST `P-MOV-28` ("Exception (accepted): ...") name the exception; the orchestrator removes both when this lands.

## Design

Rule: in `blockedOpenRays`, the body test of an orb with `thrusterBone == Bone::k_chest` passes when its flame along the cell representative clears `suitBody(suit)` or the parts of `thrusterTuckedBody(suit, n * k_thruster_tuck_step)` for some `n` in `1 .. k_thruster_tuck_steps - 1`. Every other orb keeps the rest test. Chest orbs do not move with the tuck, so the ray starts where it does today. Build the eight tucked bodies once per `buildModel`, not per cell.

Dependency: `pack_shell` cannot include `thruster_firing.hpp` (the edge runs the other way). So the tuck names move to a new leaf `src/unbound/animation/thruster_tuck.{hpp,cpp}`, target `:thruster_tuck` (deps: `//unbound/common:fundamental_types`, `//unbound/common:suit`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/modelling:frame_offset`, `//unbound/modelling:suit`; visibility public). `thruster_firing.hpp` includes `thruster_tuck.hpp` and `:thruster_firing` depends on `:thruster_tuck`, so its users compile unchanged. `:pack_shell` gains `:thruster_tuck`. New edges, both inside `animation`: `pack_shell -> thruster_tuck`, `thruster_firing -> thruster_tuck`; no cycle.

Probe `generated/probe/pack-carve-1/` (BASE `7b06078`; four sanity lines held, among them today's pack values of probe `mains-1`; one fix, a missing `<array>` include in the probe's own test). The rule on a scratch tree, every right main of every suit, leans 0 to 20 degrees in half degrees, world-down in body axes `(0, sin lean, -cos lean)`, table step `thrusterTuckStep(flightTuck(lean))`:

- Every main's table bit is set at every lean up to 15 degrees on all three suits, the upper mains' up to 20 (today the upper mains' bits are clear from 13 degrees).
- Pack removed, counted on a 5 mm grid: light 1 point of 20964, medium 240 of 33769 (30 cm³ per side, 0.7%), heavy 364 of 59623 (45 cm³ per side, 0.6%); nothing added. The cuts go through the shell where a column crosses it (the deepest removed points lie on the mid-plane under the pack, medium `(0, -148, 1070)`, heavy `(0, -183, 1127)`).
- New cut rays per orb: light lower main 2; medium lower main 3, upper main 14; heavy lower main 3, upper main 14, lower outer 6, rear 1, shoulder 1, waist 2.
- Building the three pack models takes 101 ms instead of 58 ms, once per process.
- The whole suite passes with the rule (755 targets), the 12.5 degree exception still in place.

One thing the table hides: on the medium between 12.5 and 15.5 degrees the exact flame keeps 24 mm from the pack where the rule asks 25 (the cell's own representative keeps 25). That is the cell grid's resolution, as everywhere in the table; nothing is drawn through anything.

### Public API sketch

New `src/unbound/animation/thruster_tuck.hpp`: the file comment "The body and orbs of a suit with the legs seated at a flight tuck, and the step grid the thruster clearance tables and the pack carve share. Pure; presentation only.", then, moved verbatim from `thruster_firing.hpp` with their Doxygen: `k_thruster_tuck_step`, `k_thruster_tuck_steps`, `ThrusterTuckedBody`, `thrusterTuckedBody`, `thrusterTuckStep`. `thruster_tuck.cpp` takes `thrusterTuckedBody`'s definition and the file-local helpers only it uses (`turnedAboutHip`, `roundedOffset`, `shiftedOffset`, and copies of `mmOf`, `pointOf`).

`src/unbound/animation/pack_shell.hpp`, `packBodyOutsideMm`, in the sentence that defines the cut rays, replace "along which the orb clears the body (`!flameObstaclePart(suitBody(suit), c_i, R_i, e, k_thruster_flame_length)`)" by:

```
///   along which the orb clears the body at rest (`!flameObstaclePart(suitBody(suit), c_i, R_i, e,
///   k_thruster_flame_length)`) or, for a chest orb, with the legs seated at some tuck step (the
///   same test over `thrusterTuckedBody(suit, n k_thruster_tuck_step).parts` for some `n` in `1 ..
///   k_thruster_tuck_steps - 1`, animation/thruster_tuck.hpp)
```

and add to the Consequences: "for every chest main and every forward lean `t` in `[0, k_air_lean_max]`, the cell of `(0, sin t, -cos t)` is clear in `buildThrusterClearance(suit, thrusterTuckStep(flightTuck(t)), k_thruster_flame_length)` (animation/thruster_firing.hpp, animation/body_motion_drive.hpp) on every shipped suit;". Also update the file comment's first paragraph if it says the pack is cut for rest cells only (it does not today).

`src/unbound/animation/thruster_firing.hpp`, `buildThrusterClearance(suit, tuck_step, length)`: replace "The pack test is the rest pack's at every step (`exhaustClearsPack`, the pack body carved for the cells clear at rest), so a cell the rest pack blocks stays blocked at every tuck." by "The pack test is `exhaustClearsPack` at every step: the pack body does not move with the legs and is carved for every cell a chest orb's flame clears at rest or at some step."

`src/unbound/animation/body_motion_drive.hpp`, `k_flight_tuck_gain`:

```cpp
/// \brief How many radians the hips bend forward per radian of forward flight lean (engineering:
///   the smallest of 2, 2.5, 3 at which every main thruster fires straight down at every lean up
///   to `k_air_lean_max`).
inline constexpr double k_flight_tuck_gain = 2.5;
```

### Existing tests

- `src/unbound/app/flight_tuck_smoke_test.cc`: `promisedDown` loses the `k_main_upper` branch and its `lean` parameter's use; the comment above it becomes "Whether `k_flight_tuck_gain`'s claim covers a main of role `r`: every main."
- `thruster_firing_test.cc`'s tuck tests keep including `thruster_firing.hpp`; no change expected. No other test failed in the probe.

### Blast radius

| Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|
| `//src/unbound/animation:thruster_firing` (declarations move out, one include added) | 65 |
| `//src/unbound/animation:pack_shell` (Doxygen; `.cpp` rule) | 67 |
| `//src/unbound/animation:body_motion_drive` (Doxygen only) | 98 |

Two modules (`animation`, one test in `app`). Changed files: `thruster_tuck.{hpp,cpp}` (new), `thruster_firing.{hpp,cpp}`, `pack_shell.{hpp,cpp}`, `body_motion_drive.hpp`, `animation/BUILD.bazel`, `flight_tuck_smoke_test.cc`, the issue file, the shots script. About 60 coder turns.

### Derived data

None checked in. Pack models, the drawn pack mesh and the clearance tables rebuild at start-up. No simulation, wire or map input; kernel hashes untouched.

## Acceptance criteria

- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
- `thruster_firing.hpp` no longer declares `k_thruster_tuck_step`, `k_thruster_tuck_steps`, `ThrusterTuckedBody`, `thrusterTuckedBody` or `thrusterTuckStep`; `thruster_tuck.hpp` declares them with unchanged Doxygen; `pack_shell.cpp` does not include `thruster_firing.hpp`.
- For every suit, every main pod (`k_main_lower`, `k_main_upper`, `k_main_lower_outer`, `k_main_rear`) and every lean from 0 to `k_air_lean_max` in half degrees, the cell of `(0, sin lean, -cos lean)` is clear in `buildThrusterClearance(suit, thrusterTuckStep(flightTuck(lean)), k_thruster_flame_length)`.
- `suitExhaustRays` returns what it returned before (its existing tests pass untouched; `thruster_firing.cpp`'s `suitExhaustRays` is not edited).
- `grep -rn "26-11-17-09" src unbound` is empty; `k_flight_tuck_gain`'s Doxygen and `flight_tuck_smoke_test.cc` name no role exception and no 12.5 degrees; `docs/issues/low-26-11-17-09-*.md` is deleted.
- The commit message names `generated/sv/pack-tuck-carve/` with `before/` and `after/` shots (see Playtest steps).

## Test contract

`thrusterTuckedBody`, `thrusterTuckStep` (now in `thruster_tuck.hpp`): contracts unchanged; the existing tests cover them. Nothing new.

`packBodyOutsideMm`:
- For every suit and every chest orb `i`, every open cell `c` (`thrusterCellOpen`) with representative `e` whose flame clears the rest body or the parts of `thrusterTuckedBody(suit, n * k_thruster_tuck_step)` for some `n` in `1 .. k_thruster_tuck_steps - 1`: `exhaustClearsPack(suit, i, e, k_thruster_flame_length)` is true.
- An orb that does not ride the chest gets no cut from a tucked body: for a foot orb and an open cell its flame clears only on a tucked body, the pack value along that ray is not promised (do not assert either way).
- Mirror symmetry, the floor `-k_pack_shell_mm`, the cavities and the outlet relations of the existing Doxygen still hold (existing tests).

`buildThrusterClearance(suit, tuck_step, length)`:
- Step 0 equals the rest table bit for bit (existing).
- The flight claim: for every suit, every main pod and every lean `t` from 0 to `k_air_lean_max` in half degrees, the bit of `thrusterClearanceCell((0, sin t, -cos t))` is set in the table of step `thrusterTuckStep(flightTuck(t))` at `k_thruster_flame_length`.

Smoke: the flight tuck smoke (`flight_tuck_smoke_test`) with no role exception: after jetting straight up at `k_air_lean_full_speed` for its run, every main of every suit fires in `thrusterPodPoses` with the table of the drawn tuck's step.

Must not be tested: 12.5 or any lean in degrees other than the range ends; cell indices; the number of cut rays; removed volume; `exhaustClearsPack` along an exact direction that is not a cell representative; build time.

## Playtest steps

No new step. `P-MOV-28` loses its sentence "Exception (accepted): on the medium and heavy the two upper mains go dark above about 12.5 degrees of forward lean (ISSUE 26-11-17-09);" and is played again on the medium and the heavy: flying forward fast with the jet held, all main flames stay lit.

Shots for the art critic in `generated/sv/pack-tuck-carve/{before,after}/<faction>/`, by a script `generated/sv/pack-tuck-carve/shots.sh` modelled on `generated/sv/thruster-roots-stacked/extra.sh` (before from `main`'s scene viewer binary, after from the branch's). Per faction (`--ego-team` 0 merc, 1 core, 2 deep), common flags `--suit-model mesh --size 1280x720 --camera free --camera-frame body --weapons sword,none,none,none,none,none --mesh-view clay --at 500`:

| Name | `--suit` | `--camera-at` | `--look-at` | `--fov` |
|---|---|---|---|---|
| `heavy_low_back` | heavy | `0,-1150,900` | `0,-170,1240` | 35 |
| `heavy_under` | heavy | `0,-700,600` | `0,-200,1130` | 35 |
| `heavy_quarter` | heavy | `750,-850,1000` | `60,-170,1230` | 30 |
| `medium_low_back` | medium | `0,-1100,780` | `0,-150,1120` | 35 |
| `medium_under` | medium | `0,-650,520` | `0,-170,1050` | 35 |
| `medium_quarter` | medium | `700,-800,900` | `50,-150,1110` | 30 |

Correct: the pack's underside and the lower-main cowls show a few more shallow flutes running down and forward; the pack still reads as one closed body. Wrong: a hole through to the back, a loose sliver or fin, a cowl cut off from the spine.

## Sequencing

1. `shots.sh` and the `before/` shots.
2. `thruster_tuck.{hpp,cpp}` and its BUILD target; `thruster_firing.{hpp,cpp}` lose the moved names, the header includes `thruster_tuck.hpp`, `:thruster_firing` depends on `:thruster_tuck`. Pure move; the tree builds and every test passes unchanged. One commit.
3. `pack_shell.cpp` (the rule), `:pack_shell` depends on `:thruster_tuck`, `pack_shell.hpp` and `thruster_firing.hpp` Doxygen. One commit.
4. `body_motion_drive.hpp` Doxygen and the `\todo`, `flight_tuck_smoke_test.cc`, the issue file. One commit; then the `after/` shots.

Disjoint from `PLAN-thruster-trunk-join` (render) and `PLAN-heavy-shoulder-pod-clear` (it moves the heavy's shoulder orb, a chest orb with one new cut ray here; either order works, the pack rebuilds from the layout).

## Out of scope / follow-ups

- The waist thruster's forward limit at rest (the rear foot thruster, 6 degrees) and the shoulder thruster's inward limit: other orbs, not the pack.
- A finer table grid or an exact per-frame pack test, which would remove the 1 mm cell effect noted in Design.

## Open questions

None.

## Ready checklist (planner)

- [x] Moved declarations keep their Doxygen; changed Doxygen is quoted.
- [x] Every number has a source (probe rows); `0.7% = 240 / 33769`, `0.6% = 364 / 59623`, `30 cm³ = 240 × 0.125`, recomputed.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The premise carries a probe result with passed sanity lines; derived data is listed.
- [x] No new playtest ID; ISSUE 26-11-17-09 exists; shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] New edges stay inside `animation` and point at a new leaf; no cycle.
- [x] Blast radius filled in; the move is a step of its own; the plan fits the size limit.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

The smoke without the exception was run on the scratch rule (`generated/probe/pack-carve-2/`, BASE `dfeed76`, sanity held, no fixes): it passes; at the end of its run every main of every suit fires (drawn tuck 37.5 degrees, step 7). The heavy's two shoulder thrusters are dark there, which is `PLAN-heavy-shoulder-pod-clear`'s subject, not the pack's.

Not established: how the extra flutes look (the prober cannot render).
