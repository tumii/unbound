# PLAN-replay-pov-knowledge: a replay's first-person view shows what that agent's side knew

Status: ready
Pair: normal
Backlog source: docs/backlog/short-videos.md, video 4 ("once it is spotted by wrist laser by the medium in mid field, once by a spotter turret placed on its route, both times a short pov of from the heavy showing the ping and full information that is relayed")
Concept sources: none (no guidance row decides what a replay shows of enemies; the developer decided: "POV uses its team's knowledge").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today a replay draws every enemy in full, so a spot ping reveals nothing on screen.
With this plan, a replay camera that follows an agent in first person draws enemies as that agent's side knew them, with the same knowledge rules as live play. Video 4 can then show a hidden light becoming known the moment the medium's wrist laser or a marker turret marks it.
Third-person follow, free fly and top view keep seeing everything.
Part 4 of the series (`PLAN-unbound-alphabet.md`, follow-ups); it needs `PLAN-track-chase-pov` merged first (a track's `pov <id>` is what puts a capture into an agent's first person, and both plans edit near the same shell code).

## Scope

- In:
  - `shell::firstPersonFollowTarget(CameraState const&)`;
  - `app::updateLocalKnowledge` taking the replay's first-person agent and stepping that agent's side during a replay;
  - `main.cpp` passing it.
  - This applies to interactive replays and captures alike.
- Out:
  - live spectators (bodiless in a live match keep today's rule);
  - the HUD of the followed agent;
  - any change to knowledge rules, `stepKnowledge`, the marker or spotting code;
  - recording knowledge into replay files.

## Current state

- `src/unbound/app/local_knowledge.hpp`/`.cpp` (target `//src/unbound/app:local_knowledge`):
  - `updateLocalKnowledge(worker, view, map, local_agent_id)` returns nullptr during a replay (`view.replay_playback.active`); otherwise it uses `knowledgeSideFor(view.local.has_body, local_agent_id, view.local.server_team)`.
  - It submits `previewWorld(PreviewFrame{tick = view.world_tick, ego_has_body = view.local.has_body, ego = view.local.state, others, deployables, flags})` when `worker.wants(view.world_tick, side)`, and returns `&worker.knowledgeFor(side, view.world_tick)`.
  - It never blocks; the result lags one call.
- `src/unbound/app/main.cpp:1711-1715`: `if (map_changed) knowledge_worker.reset();` then `frame.knowledge = updateLocalKnowledge(knowledge_worker, *view, shared_map, view->local.agent_id.value_or(k_ego_agent_id))`, before `stepShell`.
- `unbound/kinematics/knowledge.hpp` `knowledgeSideFor(has_body, agent_id, server_team)`: team 1..k_max_teams gives `{team, id}`; team 0 with a body gives `{0, id}`; otherwise nullopt.
- `shell/frame_scene.hpp:94-97`: with a non-null `knowledge`, each `RenderAgent::info` is `infoFor(*knowledge, bot)`; null draws everything.
- `shell/shell.hpp:43-49`: `ShellState::cameras` is a `CameraState` (`shell/cameras.hpp`, target `//src/unbound/shell:cameras`). Its `spectator_camera` (`ui/spectator_camera.hpp`) reports `mode()` (`k_follow` when following), `followView()` (`k_first`/...) and `target()`.
- In a replay every agent is in `view.others`; `cameraTrackShot` finds the recorded viewer there by id (`shell/camera_track.hpp`).
- `knowledgeDue` starts over when the side changes or the tick goes backwards (`visibility/knowledge.hpp`), so a new POV agent or a replay seek starts from no knowledge and gathers per the normal rules.
- `docs/status/presentation.md` line 27: "teammates, spectators and replays see all" (the orchestrator rewrites it when this lands).

## Design

No new dependency edge: `app:local_knowledge` gets a plain `std::optional<std::uint64_t>`, and `main.cpp` (which links both shell and app) computes it from `ShellState::cameras`.

- `firstPersonFollowTarget(state)`: `state.spectator_camera.mode() == SpectatorMode::k_follow && state.spectator_camera.followView() == FollowView::k_first` → `target()`; otherwise nullopt. Pure.
- `updateLocalKnowledge(worker, view, map, local_agent_id, replay_pov_agent)`:
  - Outside a replay: unchanged.
  - In a replay (`view.replay_playback.active`): if `replay_pov_agent` names an agent of `view.others`, the side is `knowledgeSideFor(true, *replay_pov_agent, that agent's spawn.team_id)`; any other case gives no side (return nullptr, worker untouched).
  - With a side, the same collect, submit and return as today.
- `main.cpp` passes `firstPersonFollowTarget(shell.cameras)` (last frame's camera state: the call precedes `stepShell`). The knowledge therefore follows the POV one frame late, well within the 100 ms `k_knowledge_period`.
- Behaviour that follows from existing rules, stated for the reviewer:
  - when the camera takes a new first-person agent of another side, the side changes and knowledge starts over;
  - a teammate of the POV agent, and the agent itself, draw in full (`isKnowledgeSubject`);
  - the knowledge marker and the HUD read the same `frame.knowledge`.

### Public API sketch

```cpp
// src/unbound/shell/cameras.hpp
/// \brief The agent the spectator camera follows in first person, if it does.
/// \detail state.spectator_camera.target() when its mode() is SpectatorMode::k_follow and its
///   followView() is FollowView::k_first; nullopt in every other mode or view (free fly, top
///   view, a flight to an agent, third person). Pure.
[[nodiscard]] std::optional<std::uint64_t> firstPersonFollowTarget(CameraState const& state);

// src/unbound/app/local_knowledge.hpp
/// \brief The local side's knowledge for this frame, stepped on `worker`.
/// \pre `view.others`, `view.deployables`, `view.flags` and `map` are non-null; `map` is the map
///   `view` plays on.
/// \detail The side: outside a replay (`!view.replay_playback.active`)
///   `knowledgeSideFor(view.local.has_body, local_agent_id, view.local.server_team)`; in a replay,
///   when `replay_pov_agent` is set and an agent of `view.others` has that `spawn.agent_id`,
///   `knowledgeSideFor(true, *replay_pov_agent, <that agent>.spawn.team_id)`, else nullopt.
///   No side: returns nullptr and leaves `worker` untouched (no collect, no submit). With a side:
///   <existing text: collect, submit when wanted, return knowledgeFor>.
[[nodiscard]] TeamKnowledge const* updateLocalKnowledge(
    KnowledgeWorker& worker, SessionView const& view, std::shared_ptr<GameMap const> const& map,
    std::uint64_t local_agent_id, std::optional<std::uint64_t> replay_pov_agent);
```

### Blast radius

- `src/unbound/shell/cameras.hpp`: `//src/unbound/shell:cameras`, rdeps 20; an added declaration only (no layout change).
- `src/unbound/app/local_knowledge.hpp`: `//src/unbound/app:local_knowledge`, rdeps 8; a signature change whose one caller is `main.cpp`.
- Files: `cameras.hpp`, `cameras.cpp`, `local_knowledge.hpp`, `local_knowledge.cpp`, `main.cpp`; 5 files, 2 modules (shell, app), about 35 coder turns.

### Derived data

None: no state, wire, replay or kernel change. `docs/status/presentation.md`'s "replays see all" sentence is the orchestrator's to rewrite on merge.

## Acceptance criteria

- `firstPersonFollowTarget` returns the target exactly in first-person follow (pinned by a shell cameras test).
- `updateLocalKnowledge` in a replay returns nullptr with no POV agent or an unknown id, and a knowledge for the POV agent's side otherwise; outside a replay its result is unchanged (pinned by `//src/unbound/app:local_knowledge` tests).
- `main.cpp` passes `firstPersonFollowTarget(shell.cameras)`; `git grep -n "updateLocalKnowledge(" src/unbound/app/main.cpp` shows the fifth argument.
- P-REP-29's capture shows the knowledge rule (playtest).

## Test contract

- `firstPersonFollowTarget`:
  - modes: free fly (fresh camera), `followInstant(X, k_first)` → X, `followInstant(X, <third-person view>)` → nullopt, top view, a flight to an agent (`flyToAgent`) before it arrives → nullopt.
- `updateLocalKnowledge`:
  - Classes: a non-replay view (result as before, for a bodied team-1 view and a bodiless team-0 view); a replay view with no POV (nullptr, and the worker gets no submit: use the worker's observable `wants` state or a fresh worker's `knowledgeFor` side); a replay with a POV id absent from `others` (nullptr); with a POV agent of team 2 (the returned knowledge's `side` is `{2, id}`); with a POV agent of team 0 (side `{0, id}`).
  - Use the "wait idle after every call" pattern the existing contract documents to observe a stepped result.
- Do not test: knowledge rules themselves (covered by `visibility` tests), rendering of `info`, frame timing of the one-frame lag.

## Playtest steps

- P-REP-29 Spot ping in a replay POV. Needs a recording with a laser mark. Record one live:
  1. `./play --host` on `t2_katabatic` in tdm with two clients, or a host plus one joiner.
  2. Player A (team 1) stands out of sight of player B (team 2), behind a ridge more than 100 m away.
  3. A third player C (team 1, medium) lasers B with the wrist laser (V) for a second.
  4. Open the host's replay with `./play --replay replays/<file>.ubreplay` and follow A in first person (F7 to A, first-person view).

  Correct: before C's laser B is not drawn, or drawn only as the knowledge rules allow (no info); during and after the laser B is drawn with its marker and information, as A saw it live. Switching to third person or free fly draws B in full at all times. Wrong: B drawn in full in A's first person before the mark (the old rule), or B never shown after the mark. Over-corrected: teammates of A or A's own body hidden.

## Sequencing

1. `cameras.hpp`/`.cpp`: `firstPersonFollowTarget`. Builds alone.
2. `local_knowledge.hpp`/`.cpp` and `main.cpp`: the new parameter and the replay side, in one commit (the signature and its one caller), so the tree stays green.

Starts after `PLAN-track-chase-pov` merges (both touch the shell's replay-camera code and the POV captures need its `pov <id>`); disjoint from `PLAN-unbound-alphabet`, `PLAN-clip-edit-cards` and `PLAN-scene-replay-route-agent`.

## Out of scope / follow-ups

- Live spectators following a player in first person could use the same rule; not asked for.
- Whether a laser mark and a marker turret's `marked_agent` survive into a replay world (both are state fields the replay records as part of the world) is verified in the video 4 plan's probe, before the video relies on it.
- Next parts: see `PLAN-unbound-alphabet.md` "Out of scope / follow-ups".

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here; the replay-world premise is the video 4 plan's probe.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
