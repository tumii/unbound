# PLAN-follow-first-person-viewmodel: a followed agent's first-person view shows its weapons and arms

Status: ready
Pair: normal
Backlog source: developer, while watching the 12-02 replays (not in a backlog file): "in first person view, you do not see the actual first person view (no weapons -> if you watch the replay of somebody from 1st person, you should see the first person weapon animations, too"
Concept sources: none (presentation). Developer decision: the replay POV shows what the player saw.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A spectator camera that follows an agent in first person draws nothing of that agent. This covers a replay's first-person follow, a camera track's `pov <id>`, the kill-cam and a live spectator's first-person follow. So a replay POV shows no weapon, no arms and no swap, fire or reload animation.
With this plan, the followed agent's own first-person draws (held items, arms or headless body, the grapple cord) are made exactly as the ego's own first-person view makes them, at the viewer's `self_view` level. The advent videos' first-person shots then look like the player's own screen.
The same change narrows the ego's first-person gate to the stricter `ego_first_person` condition, which closes `nit-26-10-24-07`.

## Scope

- In:
  - a pure gate `render::firstPersonSubject` (who, if anyone, is drawn as the first-person self this frame);
  - the 3D backend draws the followed agent's first-person self through the same code path as the ego's;
  - the ego block gates on that subject;
  - the `FrameScene::self_view` doc names the followed agent;
  - issue `nit-26-10-24-07` closed.
- Out:
  - the 2D backend (ISSUE 26-08-04-02);
  - the followed agent's HUD (weapon panel, crosshair kind);
  - the first-person camera roll (`first_person_tilt_percent`, ego only);
  - the wrist-beam screen-edge start (ego only);
  - viewmodel art (ISSUE 26-09-28-03, 26-11-19-06);
  - any change to `self_view` levels or `selfViewDraws`.

## Current state

- `src/unbound/render/renderer3d_impl.cpp` (target `//src/unbound/render:backend_3d`), `drawFrame`:
  - Lines 580-585: the active camera is `m_first` when `s.follow_active && s.follow_first_person`.
  - Lines 599-601: `ego_first_person = !map_select && !s.camera_override.has_value() && !s.follow_active && s.view_mode == ViewMode::k_first`, used today only for the roll.
  - Agent loop, lines 1801-1810: `if (insideFollowCamera(s, agent.state)) { observeUndrawnThrusters(...); render::addBucklerViewDome(...); continue; }`. The followed agent draws nothing else.
  - `insideFollowCamera` (lines 1092-1097) is `s.follow_active && s.follow_first_person && agent id == s.follow_state.spawn.agent_id`.
  - Ego block, lines 1914-2087:
    - `view_first = s.view_mode == ViewMode::k_first` (the ISSUE 26-10-24-07 comment);
    - `fp = render::selfViewDraws(s.self_view, s.suit_model)`;
    - with `view_first` and a body: `addBucklerViewDome`, then `addFirstPersonBody` if `fp.body`, then contact shadow, ski dish, thrusters and melee swing if `fp.body_effects`, else `observeUndrawnThrusters`.
    - Then (line 2020 on), with a body:
      - `draw_held = !view_first || fp.held_items`;
      - if `draw_held`: `addWeaponBoxes`, `addSpeedLance` (state with the frame's look `stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch)`) and `addBucklerProjector`;
      - if `view_first && fp.arms`: `addFirstPersonArms`;
      - if `draw_held`: `addArmWeaponBox`, `addArm`, `addHeldPlaceable`, `addHeldThrowable` and `addCarrierArms`;
      - always: `addGrappleLine`;
      - then the spawn-hold shell without capsule in first person.
  - The ego's aim is `egoAim(s)`; every other agent's is `agentAim(s, agent)` = `withBallisticTilt(s, agent, weaponAimOf(agent, s.aim_clamp))` (lines 1084-1090).
  - Colours: the ego uses `player_color`, `player_armor_color`, `player_effect_color`; an agent `toFColor(agent.colors.player)`, `.team`, `.effect`; `weaponColor` is shared.
- `src/unbound/render/renderer_api.hpp` (target `//src/unbound/render:api`):
  - `FrameScene::follow_active`, `follow_first_person`, `follow_state`, `follow_presentation` (lines 403-409; "Never set while the ego has a body");
  - `FrameScene::self_view` doc (lines 328-334) says it is read only in the ego's own first-person view and that spectator follow and kill-cam ignore it.
- `src/unbound/render/self_view.hpp` `selfViewDraws(view, model)`: held_items / arms / body / body_effects per level.
- `docs/issues/nit-26-10-24-07-self-view-gate-ignores-override.md`: "Done when the gate and the doc agree: gate on the stricter condition, or narrow the doc." The ISSUE comment sits at `renderer3d_impl.cpp:1918-1919`.
- Every per-agent pose hold (`resolveBodyMotion`, `resolveArmFollow`, `resolveHandFollow`, lines 770-850) is already resolved for every `s.agents` entry with `agentAim`, so the followed agent's arm and hand poses exist.

## Design

One new leaf header with the pure gate, then a refactor of the ego block into a member that draws "the first-person self" of a subject, called for the ego or for the followed agent.

- New `src/unbound/render/first_person_subject.hpp`, target `//src/unbound/render:first_person_subject` (header only, deps `:api`), with `FirstPersonSubject` and `firstPersonSubject` (API below).
- `renderer3d_impl.cpp`:
  - Compute `subject = render::firstPersonSubject(s, map_select)` once in `drawFrame`, next to `ego_first_person`.
    - Replace the `ego_first_person` local by `subject == FirstPersonSubject::k_ego`; the roll line keeps its meaning.
  - New private member `drawFirstPersonSelf(FrameScene const& s, FirstPersonDraw const& d, ...)`, where `FirstPersonDraw` is a file-local struct:
    - `PlayerState const& state` (for the ego `s.ego`, for the followed agent `agent.state`);
    - `PlayerState const& look_state` (the ego: `stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch)`; the followed agent: `agent.state`);
    - `AgentPresentation const& presentation`;
    - `WeaponAim aim` (ego `egoAim(s)`, agent `agentAim(s, agent.state)`);
    - `BodyMotion motion`;
    - the three colours.
    - It contains exactly the first-person branches the ego block runs today with `view_first` true, in today's order: buckler view dome; `fp.body` body; `fp.body_effects` effects or `observeUndrawnThrusters`; then the held items, arms, arm weapon box, arm, placeable, throwable, carrier arms, grapple line and the spawn-hold shell without capsule.
    - `fp = selfViewDraws(s.self_view, s.suit_model)` as today.
  - Ego block: `if (subject != k_ego && s.ego_has_body)` → today's third-person branch, unchanged; `else if (s.ego_has_body)` → `drawFirstPersonSelf` with the ego's inputs.
    - The held-items section after the jet trails keeps its place in the draw order. The member may be split into two calls ("body part" before the jet-trail flush, "held part" after it) when the order matters for translucency; the coder keeps today's order exactly.
  - Agent loop: the `insideFollowCamera` branch becomes `if (subject == k_followed && agent id == s.follow_state.spawn.agent_id)`. It calls `drawFirstPersonSelf` with the agent's inputs and colours (both parts, in the same order relative to the jet-trail flush as the ego's), then `continue`.
    - `insideFollowCamera` is deleted or rewritten to read the subject.
  - `wrist_hidden` (line 2093) stays ego-only and reads `subject == k_ego` instead of `view_first`.
- `renderer_api.hpp` `FrameScene::self_view` doc: "Read by the 3D backend for the first-person self (`render::firstPersonSubject`): the ego's own first-person view, or the agent a spectator camera follows in first person (replay, kill-cam, camera-track pov). Third person, chase, override cameras and the 2D backend ignore it." The rest of the comment stays.
- Delete `docs/issues/nit-26-10-24-07-self-view-gate-ignores-override.md` and its ISSUE comment.

Behaviour that follows, stated for the reviewer:
- the kill-cam (which follows the killer in first person) and a live spectator's first-person follow also show the weapon;
- with a camera override and a body in `k_first` the ego now draws its full third-person body, which is the stricter gate the issue asks for (no game path reaches it today).

### Public API sketch

```cpp
// src/unbound/render/first_person_subject.hpp
namespace unbound::render {

/// \brief Whose suit the 3D backend draws as the first-person self this frame.
enum class FirstPersonSubject : std::uint8_t {
    k_none,      ///< no first-person self: every agent and the ego draw as seen from outside
    k_ego,       ///< the ego's own first-person view
    k_followed,  ///< the agent `scene.follow_state` names, followed in first person
};

/// \brief The first-person subject of `scene`.
/// \detail In order: `map_select` or `scene.camera_override` set -> k_none;
///   `scene.follow_active` -> k_followed when `scene.follow_first_person`, else k_none (the
///   ego is never the subject while a follow camera is active);
///   `scene.view_mode == ViewMode::k_first` and `scene.ego_has_body` -> k_ego; otherwise k_none.
///   Total over every input. Pure.
[[nodiscard]] FirstPersonSubject firstPersonSubject(FrameScene const& scene, bool map_select);

}  // namespace unbound::render
```

`map_select` is `drawFrame`'s `!playing` (the map-select camera). Defined `inline` in the header (or `constexpr` where `FrameScene` permits); no `.cpp`.

### Blast radius

- New `first_person_subject.hpp`: new target, rdeps 1 (`backend_3d`) plus its test.
- `renderer3d_impl.cpp` (`//src/unbound/render:backend_3d`, a `.cpp`): rdeps 14.
- `renderer_api.hpp` (`//src/unbound/render:api`): rdeps 237. It is a comment-only edit, in a step of its own (step 3) so that the large rebuild happens once.
- Files: `first_person_subject.hpp`, `render/BUILD.bazel`, `renderer3d_impl.cpp`, `renderer_api.hpp`, the issue file deleted. That is 4 changed files plus a deletion in 1 module (render), about 60 coder turns. The refactor of a long draw block is the bulk.

### Derived data

None: no state, wire, replay, layout or baked data. `docs/status/presentation.md` "Cameras: first person on the posed head (`self_view`; ...)" gains "also for an agent followed in first person". That is the orchestrator's edit on merge.

## Acceptance criteria

- `firstPersonSubject` follows its Doxygen for every input class (pinned by `//src/unbound/render:first_person_subject_test`).
- In `renderer3d_impl.cpp`:
  - `git grep -n "insideFollowCamera\|ViewMode::k_first" src/unbound/render/renderer3d_impl.cpp` shows no gate of the ego block or of the agent loop on `view_mode` alone;
  - both read the subject.
- One member draws the first-person self for both the ego and the followed agent (read in the diff): no second copy of the held-item calls for the followed agent.
- `nit-26-10-24-07` file and its ISSUE comment are gone; `python3 scripts/check_docs_refs.py --check` passes.
- With `self_view = med`, P-REP-32 shows the followed agent's weapon and arms in a replay POV; at `none` it shows none (playtest).
- `tools/run_tests.sh` passes (the scene viewer and capture smoke tests draw through this code).

## Test contract

- `firstPersonSubject` (`//src/unbound/render:first_person_subject_test`, a default `FrameScene` per case):
  - map select (`map_select` true) with every other field as for k_ego → k_none;
  - `camera_override` set, `view_mode` k_first, `ego_has_body` → k_none;
  - `follow_active` and `follow_first_person` → k_followed (also with `view_mode` k_first);
  - `follow_active` without `follow_first_person` → k_none;
  - no follow, `view_mode` k_first, `ego_has_body` → k_ego;
  - the same without a body → k_none;
  - `view_mode` k_third or k_side with a body → k_none.
- Smoke: the existing scene-viewer and capture smoke tests in `tools/run_tests.sh` must pass unchanged. No pixel assertion on the drawn viewmodel.
- Do not test: draw calls, draw order, colours, `self_view` level tables (covered by `self_view_test`).

## Playtest steps

- P-REP-32 Weapons in a replay's first-person view.
  1. With `self_view = med` in `configs/tumi.graphics.cfg`, run `./play --replay replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay`.
  2. F7 to a player, first-person view; watch a weapon swap, a disc shot and a grapple.
  3. Repeat with `self_view = none` and `self_view = high`.
  4. Die in a live match and watch the kill-cam.

  - Correct: the weapon, arms (med) or headless body (high), the swap and fire animations and the grapple cord draw as in that player's own first-person view, with no body or capsule wall filling the screen; at `none` nothing of the suit draws; the kill-cam shows the killer's weapon.
  - Wrong: no weapon in first-person follow; the weapon drawn at a wrong place, lagging the view, or pointing elsewhere than the crosshair.
  - Over-corrected: the full third-person body or the capsule shell draws around the camera; the ego's own first-person view changed (compare live play at each level).

## Sequencing

1. `first_person_subject.hpp` and its `cc_library` in `render/BUILD.bazel`. Builds alone.
2. `renderer3d_impl.cpp`:
   - add the `first_person_subject` dep to `backend_3d`;
   - add the subject, the `drawFirstPersonSelf` member and the ego block on it, with no change for the ego;
   - make the agent-loop branch for the followed agent;
   - delete the issue file and its comment.
   - One commit or two (ego refactor first, then the followed agent); each builds.
3. `renderer_api.hpp`: the `self_view` doc sentence (comment only, the 237-target rebuild).

Disjoint from `PLAN-spectator-flyto-speed` and from the highlights plan; it can run in parallel with either.

## Out of scope / follow-ups

- The followed agent's HUD (weapon panel, ammo, crosshair) in a replay POV: the `pov` HUD preset shows the ego's HUD only.
- The first-person roll (`first_person_tilt_percent`) and the wrist beam's screen-edge start for a followed agent.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (the draws reuse the ego's poses on the followed agent's state, whose holds are already resolved).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
