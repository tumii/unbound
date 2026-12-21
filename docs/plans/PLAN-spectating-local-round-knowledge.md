# PLAN-spectating-local-round-knowledge: the frame's round knowledge stepped from the published view

Status: ready
Branch: feature/spectating
Pair: low
Backlog source: docs/backlog/improve-spectating.md: "spectator: ... only see the things your team knows of"
Concept sources: guidance/unbound - hud.csv row "minimap: freely scaleble, same view as spectator top-view but ofc. only known objects are shown."; runway `PLAN-RUNWAY-spectating.md` decisions D5, D12.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

K1 gave a pure `visibility::stepRoundKnowledge`. Nothing steps it yet. K2c's scene filter needs, every frame, what the watcher's side knows of enemy rounds, deployables and explosions.

This plan adds one app-side function that steps it from the published `SessionView` and the side's agent knowledge.

It runs on the frame, not on the knowledge worker. An explosion lives 350 ms in the world (`k_explosion_visual_lifetime_ns`, `physics/world_step.cpp:61`). A worker step arrives one knowledge period (100 ms, `visibility::k_knowledge_period`) or more after the world it read. A known blast would then be hidden for up to half its life. The step is cheap: spheres are one per living teammate plus the side's flag stands, tested against each round's segment.

## Scope

- In: `app::LocalRoundKnowledge` and `app::updateLocalRoundKnowledge`, in a new target `//src/unbound/app:local_round_knowledge`.
- Out:
  - Calling it from `main.cpp` and filtering the scene (K2c).
  - Any change to the knowledge worker, `updateLocalKnowledge` or K1's rule.

## Current state (read at a74a940bb on `feature/spectating`)

- **`src/unbound/visibility/round_knowledge.hpp`** (`//src/unbound/visibility:round_knowledge`, K1) has `stepRoundKnowledge(prev, world, agents, explosions)`. Its Doxygen fixes the rule:
  - it starts over when `prev.side != agents.side` or `world.tick < prev.updated_at`;
  - `explosions` are "the explosion events of the ticks since the previous call ... (an event already passed is judged again and replaces its entry)";
  - `world.projectiles` and `world.deployables` hold one element per id.
- **`unbound/state/round_knowledge.hpp`** holds `RoundKnowledge{side, updated_at, rounds, deployables, explosions}`.
- **`src/unbound/app/local_knowledge.hpp`:** `updateLocalKnowledge(worker, view, map, local_agent_id, replay_pov_agent)` returns the side's `TeamKnowledge const*`, or nullptr when the frame has no side (any live playback, or a replay without a POV agent).
- **`src/unbound/app/preview_overlays.hpp:176-180`:** `previewWorld(PreviewFrame)` builds a world with `tick`, `agents` (the ego first when it has a body, then `*others`), `deployables` and `flags`. Every other field is default, so no `projectiles`.
- **`src/unbound/shell/session_datums.hpp:339`** `SessionView` holds:
  - `world_tick`;
  - `local` (`has_body`, `state`);
  - `others`, `projectiles`, `explosions`, `deployables` and `flags`;
  - `round_epoch`, bumped on a map change, reconnect or world reset, when round ids may restart.
- **After K2a** (`PLAN-spectating-explosion-ids.md`), each `Explosion` of `SessionView::explosions` carries `owner` and `projectile_id`, the same as its `ExplosionEvent`. On a joiner, `spawn_timestamp` is the catch-up stamp of `RemoteExplosionFeed::presented`.

## Design

New `src/unbound/app/local_round_knowledge.hpp/.cpp`. Target `//src/unbound/app:local_round_knowledge`, deps:
- `:preview_overlays`;
- `//src/unbound/shell:session_datums`;
- `//src/unbound/visibility:round_knowledge`;
- `//unbound/state:round_knowledge`, `//unbound/state:knowledge`, `//unbound/state:world`, `//unbound/state:explosion` and `//unbound/state:events`.

Every edge points from app down, as `local_knowledge` does.

- The state remembers the last result, the `round_epoch` it was stepped under, and the projectile ids of the explosions already handed to the step. That set is the ids of the last call's `view.explosions`. A new explosion is passed exactly once, on the first frame it is in the view: it lives 350 ms, so no frame sequence misses it.
- The world is `previewWorld` over the view, with `projectiles = *view.projectiles`.

### Public API sketch

```cpp
namespace unbound::app {

/// \brief What updateLocalRoundKnowledge keeps from frame to frame.
struct LocalRoundKnowledge {
    /// The last result; meaningful only while `held`.
    RoundKnowledge knowledge;
    bool held = false;
    /// SessionView::round_epoch of the last step.
    std::uint64_t round_epoch = 0;
    /// The projectile_id of every explosion of the last stepped view, sorted ascending.
    std::vector<std::uint64_t> passed_explosions;
};

/// \brief This frame's knowledge of enemy rounds, deployables and explosions for `agents.side`,
///   stepped from the published view.
/// \pre `view.others`, `view.projectiles`, `view.explosions`, `view.deployables` and `view.flags`
///   are non-null; every agent's `spawn.suit_type` is valid.
/// \detail With `agents` null: `*state` becomes `LocalRoundKnowledge{}` and the result is null.
///   Otherwise:
///   1. Start over (`state->held = false`, `passed_explosions` cleared) when `state->held` and
///      (`view.round_epoch != state->round_epoch`, `agents->side != state->knowledge.side` or
///      `view.world_tick < state->knowledge.updated_at`).
///   2. world = previewWorld({tick = view.world_tick, ego_has_body = view.local.has_body, ego =
///      view.local.state, others, deployables and flags of `view`}) with `projectiles =
///      *view.projectiles`.
///   3. events: for each Explosion `e` of `*view.explosions` in order whose `projectile_id` is
///      not in `passed_explosions`, `ExplosionEvent{e.spawn_timestamp, e.owner, e.projectile_id,
///      e.source_weapon, e.position}`.
///   4. `state->knowledge = visibility::stepRoundKnowledge(held ? knowledge : RoundKnowledge{},
///      world, *agents, events)`; `held = true`; `round_epoch = view.round_epoch`;
///      `passed_explosions` = the sorted projectile ids of `*view.explosions`.
///   Returns `&state->knowledge`, valid until the next call on `state`. An `agents` older than
///   `view.world_tick` (the worker's held knowledge) is used as it is.
/// \pre `state` is non-null.
[[nodiscard]] RoundKnowledge const* updateLocalRoundKnowledge(LocalRoundKnowledge* state,
                                                              SessionView const& view,
                                                              TeamKnowledge const* agents);

}  // namespace unbound::app
```

### Blast radius

The new leaf target has no dependents yet.
Files: `local_round_knowledge.hpp` and `.cpp` (new), and `src/unbound/app/BUILD.bazel` (the library and the tester's `cc_test`). That is 3 files in one module, about 20 to 30 coder turns.

### Derived data

None.

## Acceptance criteria

1. The target, struct and function exist as sketched; the target's deps are exactly the ones listed (`scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass).
2. With `agents` null the result is null and `*state == LocalRoundKnowledge{}` (member-wise).
3. An enemy round whose owner is not known and whose path never meets a detection sphere is not known after any number of calls. Once its position comes within `k_agent_detection`'s sparse range of a living teammate, it is known, and it stays known on later calls.
4. A new enemy explosion inside a teammate's sphere is known in the result of the first call whose view holds it. A later call with the same explosion still in the view does not pass it again: `passed_explosions` holds its id, and the result's entry is the one first stepped.
5. A changed `view.round_epoch` starts over: an entry known only from before is gone.

## Test contract

- **Classes:**
  - `agents` null;
  - first call;
  - repeat call at the same `world_tick` (frames faster than ticks);
  - call at a later tick;
  - tick going back;
  - side change;
  - `round_epoch` change.
- **Rounds:**
  - an own-team round, which is not a subject, so it is known;
  - an enemy round with a known owner (agent knowledge with `quarters >= 1`);
  - an enemy round entering a teammate's sphere mid-flight;
  - an enemy round that never does.
- **Explosions:**
  - inside a sphere;
  - outside all spheres with its round known on the previous call;
  - outside with nothing known (not known);
  - the same explosion over three calls (passed once).
- **Boundaries:** none of its own; the sphere ranges are K1's and are tested there. Use positions well inside or outside them, not on the boundary.
- **Smoke:**
  - Build a `SessionView` for a team-1 watcher with two teammates and one enemy.
  - Step a `GameServer` world tick by tick while the enemy fires a disc that lands next to a teammate, and publish each world into the view's vectors.
  - Call `updateLocalKnowledge`'s side with a `KnowledgeTracker`-stepped `TeamKnowledge`, then `updateLocalRoundKnowledge` every tick.
  - `roundShown` turns true once the disc is inside the sphere, and `explosionShown(result, disc id)` is true on the tick its explosion appears.
- **Must not be tested:** sphere radii, the knowledge period, the internal sort order of `passed_explosions` beyond "contains".

## Playtest steps

None: nothing calls it until K2c.

## Sequencing

1. The header, the source and the `cc_library`. Build `//src/unbound/app:local_round_knowledge`.

It needs K1 (merged) and K2a (`Explosion::owner` and `projectile_id`). It is disjoint from every other open plan's files except `src/unbound/app/BUILD.bazel`, where it appends a new target.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief` and real `\pre` on the function.
- [x] Numbers sourced: 350 ms (`world_step.cpp:61`), 100 ms (`visibility/knowledge.hpp:25`).
- [x] Every "Current state" claim is cited from code read at a74a940bb; K2a's fields are cited from its ready plan.
- [x] Geometric premise: K1's spheres and segment test, tested there; no new geometry.
- [x] No playtest step; no IDs.
- [x] New edges `app -> visibility:round_knowledge` and `app -> state:*` follow `local_knowledge`'s.
- [x] Blast radius: a new leaf.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
