# PLAN-step-dip-draw: the step-up reads as a knee dip in view and body

Status: ready (after PLAN-step-dip-data lands; it needs `PresentationSample::step_rise`, `AgentPresentation::step_dip` and `kinematics/step_dip.hpp`)
Pair: normal
Backlog source: docs/backlog/add-stepping-height.md (part 3b)
Concept sources: as PLAN-step-dip-data (guidance/unbound - movement.csv "physics? / general" row).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

When a body steps onto a ledge, the first- and third-person view and the drawn suit no longer pop up by the step. They start at the old height, with the knees bent deeper, and rise into place over 150 ms. That is the draft's "deeper into the knees -> normal" transition, so stepping reads like a small step or a ski bump.

## Scope

- In:
  - `BodyContacts::step_lift` (`physics/body_contacts.hpp`): the tick's total step lift.
  - `step()` writes it into `PresentationSample::step_rise`.
  - A `static_assert` that `k_step_dip_cap_mm == k_step_height_mm`.
  - New render leaf `render/step_dip_view.hpp` (`drawnStepDip`).
  - 3D renderer: the drawn dip lowers the first-person camera and the third-person camera's pivot of the ego or the followed agent, and adds to `BodyMotion::drop` of every drawn suit that has a dip.
- Out:
  - The 2D slice view (capsules at the simulated position).
  - The chase camera.
  - Audio.
  - Any change to the sim's position or velocity: the kernel hash does not change (`step_rise` is a presentation sample, not state).
  - Remote agents on a joined client dip only where that client's own prediction stepped them (PLAN-step-dip-data).

## Current state

- `src/unbound/physics/body_contacts.cpp` (landed step-up) applies two lifts in its structure block: `pass_lift` (the mid-sweep pass-through, around line 212) and the deferred `lift` from `stepLift` (around line 249). It returns `BodyContacts{new_pos, new_v, impact_demand, removed_normal_speed, contact1, bounds}` (line 337); no lift total exists. `physics_world.cpp` `step()` fills `PresentationSample presentation` (around line 764) next to `presentation.dashed`.
- `src/unbound/render/renderer3d_impl.cpp` `drawFrame`, phase `render.cameras`:
  - `anchor_pos` is the ego's feet, or the followed agent's when `s.follow_active`;
  - `updateThirdPersonCamera(&m_third, anchor_pos, …)` and `updateFirstPersonCamera(&m_first, anchor_pos, anchor_suit, …)` (`render/view_cameras.hpp`) place the cameras from it.
  - This runs before `resolveBodyMotions(s)`.
- `motionOf(agent_id)` builds each suit's drawn `BodyMotion` from `m_body_motion_hold`, adding non-smoothed overlays: `foot_lift` from `m_ski_dish_draws`, which `resolveBodyMotions` fills per frame. Every suit draw goes through `motionOf`/`egoMotion`.
- `BodyMotion::drop` (`animation/body_motion.hpp`): "how far the body above the legs is lowered along its own up axis, the feet staying planted and the knees bending forward". `torsoSkeletonPose` requires `drop < restLegLength`.
  - The ski crouch adds up to `crouchDrop` (light 55, medium 80, heavy 85 mm).
  - `maxSkiFootLift(suit)` (`animation/body_motion_drive.hpp`, `restLegLength * k_ski_foot_lift_leg_share` = 0.25) is the existing extra knee bend the legs absorb on top of the crouch. The dip uses the same budget.
- Presentation per drawn agent: `s.ego_presentation`, `s.follow_presentation`, `RenderAgent::presentation`, `scenePresentationOf(scene, id)` (`render/renderer_api.hpp`). Frame time: `s.pose_ns` (`tickFromNanos(s.pose_ns)`, as the ski dish uses).

## Design

Modules: `physics` (two files) and `render` (new leaf + `renderer3d_impl.cpp`). `render:backend_3d` already depends on `//src/unbound/animation:body_motion_drive`; the new leaf adds `//unbound/kinematics:step_dip`. No new package edge (render → kinematics and → animation exist).

- `BodyContacts::step_lift`: the running sum of `pass_lift` and the deferred `lift` as applied (each ≥ 0). It is the last aggregate member, default 0.
- `step()`: `presentation.step_rise = contacts.step_lift`, also while held (a held body moves under no command but can still be carried onto a step).
- `step_up.cpp`: `static_assert(k_step_dip_cap_mm == k_step_height_mm)` (include `unbound/kinematics/step_dip.hpp`; add the dep to `:sim`).
- `drawnStepDip(suit, dip) = min(dip, maxSkiFootLift(suit))`, clamped at 0 from below. A suit whose leg budget is shorter than a full step dips only that far.
- Renderer:
  - At the top of `render.cameras`: `camera_dip = drawnStepDip(anchor_suit, stepDipAt(anchor presentation, tickFromNanos(s.pose_ns)))`. The anchor presentation is `s.follow_presentation` when `s.follow_active`, else `s.ego_presentation`.
  - Both `updateThirdPersonCamera` and `updateFirstPersonCamera` get `anchor_pos − (0, 0, camera_dip)`. `updateChaseCamera` keeps `ego_pos`.
  - In `resolveBodyMotions`, before the `s.body_motion` early return, fill a per-frame `m_step_dips` (agent id → mm, cleared each frame) with `drawnStepDip(suit, stepDipAt(presentation, tickFromNanos(s.pose_ns)))` for the ego (when `s.ego_has_body`) and every `s.agents` entry.
  - `motionOf` adds `m_step_dips[agent_id]` to `motion.drop` when the agent has a `m_body_motion_hold` entry, the same gate as `foot_lift`. With `s.body_motion` off the drawn body does not dip, but the cameras still do.

The first-person eye is placed from the feet, not from the posed head. Lowering it by the same `camera_dip` the body drops keeps the own drawn arms, guns and chest where the player saw them before the step.

### Public API sketch

`src/unbound/physics/body_contacts.hpp`, `BodyContacts`, new last member:

```cpp
    /// The sum of the upward lifts this tick's step contacts applied (resolveBodyContacts step
    /// (4): the mid-sweep pass-through lift and the deferred step lift). 0 when no step contact
    /// lifted the body. >= 0. Never includes the ground or ceiling clamps of step (6).
    Length step_lift{};
```

`step()` Doxygen (`physics_world.hpp`), presentation paragraph: "`presentation.step_rise` is the step's `BodyContacts::step_lift`".

`src/unbound/render/step_dip_view.hpp` (`//src/unbound/render:step_dip_view`, namespace `unbound::render`):

```cpp
/// \brief How far `suit`'s drawn body and its view sink for a presentation step dip of `dip`:
///   `clamp(dip, 0, maxSkiFootLift(suit))` (animation/body_motion_drive.hpp; the knee bend the legs
///   absorb on top of the ski crouch).
/// \pre `suit` valid.
/// \detail 0 for dip <= 0; equal to `dip` while dip <= maxSkiFootLift(suit); never more than
///   maxSkiFootLift(suit); non-decreasing in dip. Pure.
[[nodiscard]] Length drawnStepDip(suit::SuitType suit, MilliMeterF64 dip);
```

`renderer3d_impl.cpp` is not a public header: its new behaviour is stated in the Doxygen of `motionOf` and `resolveBodyMotions` and in the `render.cameras` block's function comment, with the rules above.

### Blast radius

- `body_contacts.hpp` in `//src/unbound/physics:sim`: 277 reverse deps. It is step 1, a member with a default only.
- `physics_world.cpp`, `step_up.cpp`: sources in `:sim`.
- New `//src/unbound/render:step_dip_view` (deps `//src/unbound/animation:body_motion_drive`, `//unbound/kinematics:step_dip`, `//unbound/common:suit`, `//unbound/common:units`); `:backend_3d` adds it.
- Size: about 8 files (body_contacts.hpp/.cpp, physics_world.cpp/.hpp, step_up.cpp, physics BUILD, step_dip_view.hpp + render BUILD, renderer3d_impl.cpp), 2 modules, about 50–70 coder turns.

### Derived data

- Kernel hashes: unchanged (`step_rise` lives in `WorldStepEvents::presentation`, which `serializeWorldState(k_full | k_loadouts)` never writes).
- Snapshot version: unchanged (PLAN-step-dip-data already bumped it for the replay fields).
- Relation tests on body numbers: none change. The drawn drop grows transiently by up to `maxSkiFootLift(suit)`, the same knee budget the ski board lift already uses. The `drop < restLegLength` precondition holds because crouch (≤ 85 mm) plus 0.25 of the leg stays below the leg (`crouchDrop` keeps hip-to-ankle above half the leg).

## Acceptance criteria

- `BodyContacts::step_lift` exists as sketched; `resolveBodyContacts` sums every applied step lift into it.
- `step()` sets `PresentationSample::step_rise` from it.
- `step_up.cpp` holds `static_assert(k_step_dip_cap_mm == k_step_height_mm)`.
- `render/step_dip_view.hpp` exists with `drawnStepDip`; `:backend_3d` depends on it.
- In `renderer3d_impl.cpp`:
  - the first- and third-person cameras take `anchor_pos − (0, 0, camera_dip)`;
  - `motionOf` adds the agent's drawn dip to `drop` under the `foot_lift` gate;
  - the chase camera is unchanged.
- `tools/run_tests.sh` passes; both kernel hashes are unchanged in the diff.

## Test contract

- `resolveBodyContacts`:
  - `step_lift` is 0 with no solids, on a wall-edge contact and on a face (wedge slope) contact;
  - on a step edge it is > 0 and at most `k_step_height_mm` plus the tick's dip below the start feet;
  - it equals the z the body gained from the step this tick (feet z after step (4) minus before it) where no other contact moved z.
- `step()`:
  - on a flat floor `step_rise` is 0 every tick;
  - each suit walking at run speed onto a 150 mm box gets `step_rise > 0` on at least one tick;
  - the sum of `step_rise` over the run is at least the box top, and at most the box top plus 2 mm per tick with `step_rise > 0`;
  - no tick's position or velocity differs from the same run before this plan (`step_rise` is reporting only; compare with a copy of the inputs through `stepWorld`, or rely on the unchanged kernel hash).
- `drawnStepDip`: dip ≤ 0 → 0; a dip below `maxSkiFootLift(suit)` → itself; above → `maxSkiFootLift(suit)`; non-decreasing; every suit.
- Smoke: each suit walks onto a 150 mm box through `stepWorld` with presentation folding (`foldWorldPresentation`). At the step tick `stepDipAt` is > 0. It is 0 again by `k_step_dip_recover_ns` after the last tick with `step_rise > 0`.
- Do not test: renderer internals (cameras, `motionOf`), which are judged by shots and the playtest; tuning values.

## Playtest steps

P-MOV-31 (after P-MOV-30): `./play --host`, a map with 0.1 m and 0.15 m boxes on flat ground (as for P-MOV-30). For light, medium and heavy, in first person, in third person (`k_third`), and spectating a bot in first person:
1. Walk slowly onto each box. The view eases up over about a sixth of a second, and in third person the knees bend and straighten. Wrong: a pop, or the view sinking below the old height. Over-corrected: a wobble or bounce, or a dip that lasts so long it reads as lag.
2. Run onto a box and straight off again. One gentle bump up, no jolt at the top.
3. Ski at speed onto a box. A short bump; the ski crouch plus the dip never shows the legs folding through the board.
4. Hop up a staircase of three 0.15 m boxes 0.5 m apart. The view rises steadily, never sinking more than one step below the body.

## Sequencing

1. `body_contacts.hpp/.cpp`: `step_lift` member and sum. Green; nothing reads it yet.
2. `physics_world.cpp/.hpp`: `step_rise` from `contacts.step_lift`. `step_up.cpp`: the `static_assert` and the `:sim` dep on `//unbound/kinematics:step_dip`. Kernel hashes unchanged; green.
3. `render/step_dip_view.hpp` + BUILD target; `:backend_3d` dep. Green.
4. `renderer3d_impl.cpp`: camera dip, `m_step_dips`, `motionOf` drop, and the Doxygen. Green.

Steps 1–2 touch `physics:sim` and are serial with any other `body_contacts.cpp` work. Steps 3–4 are disjoint from physics.

## Out of scope / follow-ups

- The 2D slice view and the chase camera stay as they are.
- PLAN region steps: region tops as steps, needing a footprint support rule for region tops (ISSUE 26-08-03-01). Once it lands it feeds the same `step_lift` and so gets the same dip.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: the step lifts themselves come from probe step-height-4, BASE f17195f (landed as the step-up); the dip adds no geometry beyond the existing knee budget; derived data is listed.
- [x] Playtest and issue IDs are free or exist (P-MOV-31 is the next after P-MOV-30); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (`step_rise` is presentation; position and velocity unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
