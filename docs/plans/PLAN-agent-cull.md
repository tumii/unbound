# PLAN-agent-cull: skip whole agents outside the view

Status: ready
Pair: low
Backlog source: docs/backlog/MAJOR3-render-mesh-lod.md (piece "A. Skip draws outside the view", second part; the rigid-mesh part has landed)
Concept sources: none. Render-side engineering only; no `guidance/` row and no `guidance/deviation-*.md` or `under-playtest-*.md` touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The 3D renderer stops posing and recording an agent whose whole drawn extent is outside the camera's view volume. Measured, a mesh-mode agent costs 24 to 190 µs of main-thread time to build and 130 to 1,717 draws to record, almost all of them primitives that the landed rigid-mesh cull does not touch; on the developer's iGPU machine 16 heavies cost 3.1 ms in `render.agents` and 4.5 ms in `render.passes`, the same whether they are on screen or not. With a 90° horizontal view about three quarters of the agents around a camera are off screen. The picture does not change.

## Scope

- In:
  - A pure leaf `render/agent_cull.hpp`: the reach constant and the whole-agent outside-the-view predicate.
  - `Renderer3d::drawWorld` (`render/renderer3d_impl.cpp`): the `render.agents` loop skips an agent that the predicate reports outside, after drawing the two things that reach farther than the body: its contact shadow and its grapple line.
- Out (non-goals and follow-ups; do not build any of these here):
  - Fewer draws for a visible agent (CORE's and MERC's tube stalks and tentacle arms are 500 to 1,650 primitives per agent): the next plan, `PLAN-tube-mesh`.
  - The ego (`render.ego`) and the first-person follow branch (`insideFollowCamera`): unchanged; one agent, almost always in view.
  - `resolveBodyMotions`, `updateDebris`, trails, name tags and HUD overlays: unchanged. They keep running for every agent, so a skipped agent's motion state, ski disc and debris are the same as today when it comes back into view.
  - A generic cull inside `EntityRenderer::addDraw` for primitives, distance culling, detail levels, any statistic of culled agents.
  - Posing once per agent instead of once per draw function (one pose is about 2 µs; not worth a plan).

## Current state

Read for this plan at `3b6a242`:

- `src/unbound/render/view_cull.hpp`, target `//src/unbound/render:view_cull` (pure, deps `:camera3d`, `:entity_vertex`): `ViewFrustum`, `viewFrustum(Mat4 const& view_proj)`, `sphereOutside(frustum, center_mm, radius_mm)` ("true only when no point of the sphere is inside the view volume"). `EntityRenderer::addRigidDraw` already drops a rigid mesh whose placed sphere is outside (`entity_renderer.cpp`, `k_rigid_cull_slack_mm`); its frustum is private to `EntityRenderer`.
- `src/unbound/render/renderer3d_impl.cpp`, target `//src/unbound/render:backend_3d`:
  - `drawWorld` builds `render3d::Mat4 const mvp = proj * view;` (line 1379) and passes it to `m_entity->begin(mvp, ...)` (line 1402).
  - The `render.agents` loop (lines 1570 to 1643) runs per `RenderAgent const& agent : s.agents`: the `insideFollowCamera` branch (buckler view dome, `continue`), then `withBallisticTilt(s, agent.state, weaponAimOf(agent.state, s.aim_clamp))`, `motionOf(id)`, `addSuitBody`, `addContactShadow`, the shield and overcharge capsules, `addSkiDish`, `addThrusters`, `addMeleeSwing`, `addWeaponBoxes`, `addSpeedLance`, `addBucklerProjector`, `addBucklerDome`, `addArmWeaponBox`, `addArm`, `addHeldPlaceable`, `addHeldThrowable`, `addCarrierArms`, `addGrappleLine`, `addSpawnHoldShell`.
  - Every call in the loop takes `*m_entity` and const data. `motionOf` and `skiDishDrawOf` are const lookups into `m_body_motion_hold` and `m_ski_dish_draws`, both filled for every agent earlier in the frame by `resolveBodyMotions` (phase `render.body_motion`, line 540). `updateDebris` builds its own list from all of `s.agents`. So skipping an agent in this loop writes no state.
  - `render::capsuleCenterUpMm(suit)` (`render/suit_render.hpp`, used at line 1360) is the height of the capsule centre above the feet; `toRenderVec3(agent.state.live.body.position)` is the feet in world mm.
- What reaches beyond the body:
  - `addGrappleLine` draws the rope to the hook, any distance; it draws nothing for an idle grapple, and `grappleCordVisible(state)` (`unbound/kinematics/agent_queries.hpp`) is `phase != k_idle`.
  - `addContactShadow` (line 1336) draws a disc up to `k_contact_shadow_range_mm` = 6000 mm below the feet (`render/contact_shadow.hpp`), only for `SuitModel::k_mesh`.
  - The speed lance is `k_speed_lance_length` = 3000 mm (`unbound/modelling/weapon/speed_lance.hpp`) from the hands; a thruster flame is `k_thruster_flame_length` = 3000 mm (`unbound/modelling/suit/thruster.hpp`) from its pod. The ski disc is at most 3 capsule radii wide at the feet, the buckler dome 1.1 half capsule heights, the spawn shell 1.35 (`ski_dish_tuning.hpp`, `animation/buckler_pose.hpp`, `view_tuning.hpp`): all shorter.
- Capsule heights 1800, 2000, 2200 mm (`unbound/common/suit/suits.hpp`).

Probes (prober, no fixes to the measured code, sanity lines reproduced):

- `generated/probe/agent-draws-2/` (BASE `3b6a242082e869078f41a42086a02086951a3ac0`; sanity: `addSuitBody`'s rigid draw count equals `suitMeshDraws` plus optics in all 27 rows; primitive counts equal round 1). The real draw functions (`addSuitBody`, `addThrusters`, `addWeaponBoxes`, `addArmWeaponBox`, `addArm`, `addCarrierArms`) run headless for a standing agent with its default loadout, 3 suits x 3 factions x mesh and body x view pitch 0, +80°, -80°:
  - Largest reach of any recorded draw from the capsule centre (centre distance plus the draw's extent): 1966 mm (heavy, pitch +80°, `addWeaponBoxes`); light 1315 mm, medium 1504 mm.
  - Per agent, mesh mode: CORE heavy 1,687 to 1,717 draws and 181 to 191 µs; MERC heavy 679 draws, 70 µs; DEEP heavy 274 draws, 56 µs; light suits 130 to 665 draws, 24 to 77 µs. Body mode: 127 to 232 draws, 17 to 35 µs. Rigid-mesh draws are 50 to 97 of those.
- `generated/probe/view-cull-1/` (BASE `f78b4b429a29652ac6894fa330542edc8bb726c4`): the plane rule behind `viewFrustum` agrees with `worldToScreen` for perspective and orthographic cameras; a 413 mm sphere at random bearings 5 to 100 m around a 90° camera is outside in 74.5 % of cases.

## Design

One module (`src/unbound/render`), one new header-only leaf, one edited function. No sim, wire, config, key, shader or thread change.

- New file `src/unbound/render/agent_cull.hpp`, target `//src/unbound/render:agent_cull` (`hdrs` only, `visibility = ["//visibility:public"]`, deps `:camera3d`, `:view_cull`). Namespace `unbound::render3d`. Pure.
- New edges `render:backend_3d -> render:agent_cull` and `render:backend_3d -> render:view_cull` (inside the render package; no rule in `scripts/dependency_rules.txt` changes).
- The agent's sphere is centred on its capsule centre with one radius for every suit, `k_agent_draw_reach_mm = 7000.0`, an engineering bound made of three measured or tabled parts:
  - 1966 mm: the largest standing reach of any draw (probe `agent-draws-2`, heavy).
  - 1556 mm: a drawn body leaning up to 90° about its feet moves its centre by at most `sqrt(2)` times half the tallest capsule (1100 mm).
  - 3000 mm: the longest attachment (speed lance, thruster flame), which starts within the reach above.
  - Sum 6522 mm, rounded up to the next 500 mm. A too-large radius only keeps an agent near the picture's edge drawn; a too-small one would make parts vanish, so the bound errs large.
- `drawWorld`:
  - Directly after `render3d::Mat4 const mvp = proj * view;` add `render3d::ViewFrustum const view_frustum = render3d::viewFrustum(mvp);`.
  - In the `render.agents` loop, directly after the `insideFollowCamera` branch and before the colour lines, add:

```cpp
                Vec3 agent_center = toRenderVec3(agent.state.live.body.position);
                agent_center.z += render::capsuleCenterUpMm(agent.state.spawn.suit_type);
                if (render3d::agentOutsideView(view_frustum, agent_center)) {
                    addContactShadow(agent.state, s.suit_model);
                    if (grappleCordVisible(agent.state)) {
                        render::addGrappleLine(
                            *m_entity, agent.state, *m_map, agent.presentation,
                            withBallisticTilt(s, agent.state,
                                              weaponAimOf(agent.state, s.aim_clamp)),
                            frame_tick, motionOf(agent.state.spawn.agent_id), cam.position,
                            grapple_line_viewport_px_per_radian);
                    }
                    continue;
                }
```

  - The rest of the loop is unchanged. The two kept calls take the same arguments as in the full path, so a rope or a shadow that is in view looks the same whether its agent is skipped or not. Draw order does not matter: opaque draws are depth-tested and translucent ones are sorted by depth in `EntityRenderer::render`.
  - `grappleCordVisible` is already available through `unbound/kinematics/agent_queries.hpp`, which the file includes.
- The loop is inline code without a Doxygen block of its own, so the rule is documented where it lives, in `agent_cull.hpp` (see sketch). Add no inline comment to the loop.

### Public API sketch

`src/unbound/render/agent_cull.hpp`:

```cpp
/// \brief How far from its capsule centre anything drawn as part of an agent can reach, in mm:
///   the body in any pose and lean, its hands, guns, carrier arms, thruster pods and flames, the
///   speed lance, the buckler's projector and dome, the ski disc, the shield, overcharge and
///   spawn shells, held items and the melee trail. Not covered: the grapple line (it runs to the
///   hook) and the contact shadow (up to `k_contact_shadow_range_mm` below the feet).
inline constexpr double k_agent_draw_reach_mm = 7000.0;

/// \brief Whether nothing an agent draws within `k_agent_draw_reach_mm` of `capsule_center_mm`
///   can be inside `frustum`: `sphereOutside(frustum, capsule_center_mm, k_agent_draw_reach_mm)`.
/// \detail `capsule_center_mm` is the agent's feet (world mm) raised by half its capsule height.
///   True only when the whole sphere is on the outer side of one plane, so an agent whose sphere
///   touches or crosses the view volume is never reported outside; false for a default
///   `ViewFrustum` and for a NaN centre. The 3D backend skips an agent this reports outside,
///   except for its grapple line and its contact shadow.
[[nodiscard]] inline bool agentOutsideView(ViewFrustum const& frustum,
                                           Vec3 const& capsule_center_mm) {
    return sphereOutside(frustum, capsule_center_mm, k_agent_draw_reach_mm);
}
```

### Blast radius

Counted with `bazel query 'rdeps(//..., <target>)' | wc -l`; the tree has 1279 targets.

| file | target | dependents |
|---|---|---|
| `render/agent_cull.hpp` (new) | `//src/unbound/render:agent_cull` | 0 before this plan; afterwards `backend_3d` and its 9 |
| `render/renderer3d_impl.cpp` (a `.cpp`, no header) | `//src/unbound/render:backend_3d` | 9 |
| `render/view_cull.hpp`, `render/suit_render.hpp`, `render/entity_effects.hpp` | | read only, not edited |

No shared header is edited. Expected size: 3 coder files (`agent_cull.hpp`, `BUILD.bazel`, `renderer3d_impl.cpp`) plus the tester's `agent_cull_test.cc`; one module; about 20 coder turns.

### Derived data

None. Checked: no sim or state change (kernel hash and snapshot version stay), no shader, no config key, no map input, no body or placement number changes (the reach constant bounds existing numbers and is not read by any relation test). The orchestrator adds the leaf to MAP's render section and one sentence to STATUS "Rendering 3D" when the plan lands.

## Acceptance criteria

- `src/unbound/render/agent_cull.hpp` declares `k_agent_draw_reach_mm` and `agentOutsideView` with the Doxygen of the API sketch and includes only `camera3d.hpp` and `view_cull.hpp`.
- `//src/unbound/render:agent_cull` has exactly the deps `:camera3d` and `:view_cull`; `:backend_3d` lists `:agent_cull` and `:view_cull`.
- `drawWorld` computes `viewFrustum(mvp)` once, from the same `mvp` it passes to `m_entity->begin`.
- In the `render.agents` loop the new block stands after the `insideFollowCamera` branch and before any other per-agent work; for an agent reported outside it calls `addContactShadow` and, when `grappleCordVisible`, `addGrappleLine` with the arguments of the full path, then `continue`s. No other line of the loop changes.
- `resolveBodyMotions`, `updateDebris` and the `render.ego` block are not edited.
- The rule holds for every suit: the sphere centre uses `capsuleCenterUpMm(agent.state.spawn.suit_type)` and the radius is the one constant, which exceeds the measured reach of the light (1315 mm), medium (1504 mm) and heavy (1966 mm) suit by at least the 4556 mm lean-and-attachment allowance.
- `bazel test //src/unbound/render:all //tools/scene_viewer:scene_viewer_smoke_test` passes, and the merge gates of CLAUDE.md (`unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check`) pass.
- Shots of `tools/scene_viewer/scenes/body_a_three_suits.sh` and `tools/scene_viewer/scenes/arm_b_railgun_fire_third_person.sh` taken on the branch show every part that the same shots on `main` show (the orchestrator runs both; the art-critic compares).
- New comments describe the code as it is: no plan name, no "now", no "new"; no inline comment is added.

## Test contract

The tester writes `src/unbound/render/agent_cull_test.cc` (target `agent_cull_test`, deps `:agent_cull`, `:view_cull`, `:camera3d`, gtest) from `agent_cull.hpp`, `view_cull.hpp` and `camera3d.hpp` alone. `Renderer3d` is not tested (it needs a GPU device).

`agentOutsideView`
- Equals `sphereOutside(frustum, center, k_agent_draw_reach_mm)` for centres inside the volume, beside it, behind the camera, beyond the far plane, and near a corner; for a perspective and an orthographic camera (`viewFrustum(projectionMatrix(cam, aspect) * viewMatrix(cam))`).
- Boundary, per plane: a centre `k_agent_draw_reach_mm + 1` mm beyond a plane is outside; `k_agent_draw_reach_mm - 1` mm beyond it is not. Build the centres from the camera (`cameraBasis`, `screenRay`), not from literal coordinates.
- A centre inside the view volume is never outside. A default `ViewFrustum` and a NaN centre give false.
- Relation that makes the constant meaningful: `k_agent_draw_reach_mm` is larger than the speed lance and thruster flame lengths (compare with the named constants only if the test target may depend on `//unbound/modelling`; otherwise leave this out).

Smoke scenario: a 16:9 perspective camera; an agent centre 30 m straight ahead is not outside; the same distance straight behind is outside; at 30 m, rotated about the camera just past the horizontal half field of view by less than the reach, it is not outside; rotated to 90° it is outside.

Must not be tested: the value 7000 (use the named constant), the composition of the bound, anything inside `Renderer3d`, the share of agents skipped.

## Playtest steps

- P-REN-70 Nothing of an agent vanishes at the screen edge (`./play --host`, server cfg `game_mode = tdm`, `map_path = maps/skatepark.fpsmap`, graphics `suit_model = mesh`, 1280x720; chat `/force bot spawn 1 8 h` and `/force bot spawn 2 8 h`; then once more with `suit_model = body`):
  - Turn slowly so agents leave across each edge at about 3 m and at about 30 m; repeat at the narrowest FOV, in third person, in the top-down map select and with the spectator camera. Watch in particular: a jetting agent just above the top edge (its flames must still hang into the picture), an agent holding the speed lance out just beside the picture, a ski-locked agent leaning on a wall, a spawning agent's shell, a raised buckler dome.
  - Watch an agent that hangs on its grapple while it is off screen with its hook on screen, and the reverse: the rope stays drawn all the way.
  - Watch the ground under an agent that flies just above the top edge: its shadow disc stays.
  - Correct: every part, flame, lance, rope and shadow is drawn while any of it is on screen, and is there in the first frame it re-enters.
  - Wrong: a flame, lance tip, rope, shadow or whole agent disappears or pops in at an edge.
  - Over-corrected: not applicable to the picture; the effect is step P-PERF-10.
- P-PERF-10 Off-screen agents cost nothing (target machine and the iGPU machine, 1920x1080, server cfg as P-REN-70, `suit_model = mesh`; chat `/force bot spawn 1 16 h`; F3 Profile window):
  - Note `render.agents` and `render.passes` facing the 16 CORE heavies at about 10 m, and with your back to all of them.
  - Correct: back-turned, `render.agents` is a small fraction of the facing figure and `render.passes` falls to about the body-mode level (baseline before this plan on the iGPU machine: 3.1 ms and 4.5 ms, the same facing and back-turned).
  - Wrong: back-turned figures equal the facing ones.
  - Report all four figures; the facing figures are the baseline for the tube plan.

## Sequencing

Each step builds on its own (`bazel build //src/unbound/render:all`). No other open plan in `docs/plans/` touches `renderer3d_impl.cpp` or `agent_cull`; a later plan that edits `entity_effects.cpp` (the tube plan) can run beside this one.

1. Add `src/unbound/render/agent_cull.hpp` as in the API sketch and the `cc_library` `agent_cull` in `src/unbound/render/BUILD.bazel` (next to `view_cull`; `hdrs` only; deps `:camera3d`, `:view_cull`). Commit.
2. In `BUILD.bazel` add `:agent_cull` and `:view_cull` to `backend_3d`'s deps. In `renderer3d_impl.cpp` include `src/unbound/render/agent_cull.hpp` and `src/unbound/render/view_cull.hpp`, add the `view_frustum` line after `mvp`, and add the block of the Design section to the `render.agents` loop. Commit.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
