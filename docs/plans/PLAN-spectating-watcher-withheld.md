# PLAN-spectating-watcher-withheld: what a team watcher's filter hides leaves no debris, trail or beam, and a carried flag stays visible

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md: "spectator: ... only see the things your team knows of"
Concept sources: runway `PLAN-RUNWAY-spectating.md` decisions D4 (an undetected enemy is not drawn in 3D or 2D, in any camera), D5 (known: at least one information quarter), D7 (kill-cam and highlights stay see-all).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

K2c (`PLAN-spectating-team-watcher.md`) erases unknown enemy bodies and deployables from a team watcher's scene lists.
Other code reads those lists, or the unfiltered world, and draws the wrong thing.
With this plan, in a team watcher's frame:

- a body the filter hides does not shatter into debris, neither on the first death-cam frame nor when its knowledge drops from one quarter to none;
- its jet trails go with it;
- the wrist beam of a hidden enemy and the beam of a hidden marker turret are not drawn;
- a flag a hidden enemy carries, and its 3D marker, stay drawn where they are: flags are public match information, and the minimap already shows them.

## Scope

- In: a list of the withheld bodies and turrets in the scene; the debris field and worker, the jet trails, the flag holder lookup (3D and 2D) and the overlay assembly reading it.
- Out:
  - Projectile streaks. A round shown on an earlier frame fades out over at most `k_trail_history_retention_ns` (1.5 s) after the filter hides it, at positions the player's own screen already drew.
  - Voice timers that stay a few seconds after the player changes team: the player heard those calls itself.
  - Rubber patches (K2c's follow-up), sounds (K3).
  - The tracked path tubes: a tracked agent is always known.
  - `buildPreviewOverlays` (scene viewer), which has no watcher.

## Current state (read at 6118dad26; K2c as on `worktree-agent-a5a7686d4a9a3c12e` at 4a03361ef)

- **Filter:** `shell/watcher_filter.hpp` has `agentShownToWatcher` and `filterSceneForWatcher`. `assembleFrame` (`shell/frame_assembly.cpp`) fills `scene.bots` and `scene.deployables` from the view, then calls the filter under `if (watcher)`.
- **Scene:** `app::buildFrameScene` (`shell/frame_scene.cpp`) turns `FrameSceneInput::bots` into `FrameScene::agents`, each passed through the local lambda `interpolate_agent`.
- **Debris:** `updateDebrisField` (`render/debris.cpp`) and `DebrisWorker::update` (`render/debris_worker.cpp`) spawn debris for every remembered suit (`field.seen`, `m_seen`) that is in no entry of this frame's suits. `Renderer3d::updateDebris` passes the ego and `s.agents`. The 2D backend draws no debris.
- **Jet trails:** `JetTrailField` (`render/jet_trail.hpp`) keeps an agent's trail for `k_jet_trail_lifetime_ns` (10 s) after it was last observed. `Renderer3d` calls `beginJetTrailFrame` before the agents loop. 3D only.
- **Flag holder:** `findHolder` (`render/renderer3d_impl.cpp`, used by the marker loop and the flag loop) and `findFlagHolder` (`render/renderer.cpp`, used by `drawFlagSlices`) are two copies of one lookup over the ego and `scene.agents`; a holder that is not found skips the flag.
- **Beams:** `agentBeamGeometry` and `turretBeamGeometry` (`app/overlay_geometry.cpp`) read the full world on the overlay worker. `assembleOverlays` (`app/world_overlays.cpp`) colours and appends them on the frame thread and has this frame's `FrameScene`. `app/main.cpp` builds the scene before it calls `assembleOverlays`.
- `drawFlagSlices` has one caller, `render/renderer2d_impl.cpp`.

## Design

1. **Withheld lists.** `withheldFromWatcher` returns what the filter is about to erase: the bodies, and the ids of the deployables. `assembleFrame` calls it under `if (watcher)`, before `filterSceneForWatcher`, on the copied `scene.bots` and `scene.deployables`, and stores the result in `FrameSceneInput::withheld_agents` and `withheld_deployables`. Without `watcher` both stay empty.
   A body that died is not in the view, so it is never withheld: a known enemy that dies still shatters.
2. **Scene.** `buildFrameScene` puts each `withheld_agents` entry through `interpolate_agent` into `FrameScene::withheld_agents`, and copies `withheld_deployables`.
3. **Debris.** `Renderer3d::updateDebris` forgets the withheld ids (`forgetDebrisSuits` on the field, or `DebrisWorker::forget`) right before it calls `updateDebrisField` / `DebrisWorker::update`. Pieces already falling stay.
4. **Jet trails.** `Renderer3d` calls `dropAgentJetTrails` with the withheld ids right after `beginJetTrailFrame`.
5. **Flag holder.** The new `render::flagHolderOf` replaces `findHolder` and `findFlagHolder`; both copies are deleted. It falls back to the withheld bodies. `drawFlagSlices` takes the scene instead of its parts, so it can call it; its Doxygen then names `flagHolderOf` as the holder rule.
   A withheld holder has no entry in the renderer's motion holds, so its flag is posed with the zero `BodyMotion`, as `motionOf` already answers for a missing entry.
6. **Beams.** `OverlayBeamGeometry` gains `deployable_id` as its last field; `turretBeamGeometry` sets it. `assembleOverlays` skips an agent beam whose `owner_id` is a withheld agent's id and a turret beam whose `deployable_id` is withheld. It filters on the frame thread, so a beam the worker built a tick earlier is hidden too.

### Public API sketch

`src/unbound/shell/watcher_filter.hpp`:

```cpp
/// \brief What a team watcher's filter takes out of the drawn world although it exists.
struct WatcherWithheld {
    std::vector<PlayerState> agents;
    std::vector<std::uint64_t> deployables;  ///< DeployableSpawn::id
};

/// \brief The agents and deployables that `filterSceneForWatcher` with the same knowledge erases.
/// \pre `rounds.side == agents.side`.
/// \detail `agents`: every entry of `bots` without agentShownToWatcher, in order. `deployables`: the
///   `spawn.id` of every entry of `deployables` without `deployableShown(rounds, d)`, in order. Pure.
[[nodiscard]] WatcherWithheld withheldFromWatcher(TeamKnowledge const& agents,
                                                  RoundKnowledge const& rounds,
                                                  std::span<PlayerState const> bots,
                                                  std::span<DeployableState const> deployables);
```

`src/unbound/render/renderer_api.hpp`, `FrameScene`, after `agents` (and the same two fields with the same meaning in `FrameSceneInput`, `shell/frame_scene.hpp`, where the bodies are not yet interpolated):

```cpp
    /// Agents with a body in the world that this frame must not draw (a team watcher's unknown
    /// enemies), posed like `agents`. Read only to place a flag one of them carries and to drop
    /// what the renderer remembers of them (debris suits, jet trails) and their beams. Empty for
    /// every other viewer.
    std::vector<PlayerState> withheld_agents;
    /// `DeployableSpawn::id` of every deployable in the world that this frame must not draw.
    std::vector<std::uint64_t> withheld_deployables;
```

`buildFrameScene`'s Doxygen gains: "Each `withheld_agents` entry is blended and posed exactly as an entry of `bots`; `withheld_deployables` is copied."
`assembleFrame`'s team-watcher paragraph gains: "scene.withheld_agents and scene.withheld_deployables are `withheldFromWatcher` of the view's others and deployables; both are empty without `watcher`."

`src/unbound/render/flag_holder.hpp/.cpp` (new, target `//src/unbound/render:flag_holder`, deps `:api` and `//unbound/state:agent`):

```cpp
/// \brief The body carrying a flag held by `agent_id`: the ego when `scene.ego_has_body` and it has
///   that id, else the entry of `scene.agents`, else the entry of `scene.withheld_agents`, else
///   nullptr. Points into `scene`.
/// \detail A withheld body is returned because a carried flag is drawn even when its carrier is not.
[[nodiscard]] PlayerState const* flagHolderOf(FrameScene const& scene, std::uint64_t agent_id);
[[nodiscard]] PlayerState const* flagHolderOf(FrameScene const&& scene, std::uint64_t) = delete;
```

`drawFlagSlices` (`render/renderer.hpp`) receives scene parts today; it takes `FrameScene const& scene` in place of its `flag_stands`, `flags`, `flag_presentation`, `slice`, `ego_has_body`, `ego`, `agents` and `aim_clamp` parameters, keeps `renderer`, `camera`, `ego_aim`, `now` and `palette`, and draws the same as before.

`src/unbound/render/debris.hpp`:

```cpp
/// \brief Drops the remembered suits of `agent_ids`, so the next `updateDebrisField` spawns nothing
///   for them when they are missing from its `suits`.
/// \detail Pieces, `primed`, the pose time and the epoch are unchanged; an id with no remembered
///   suit is ignored.
void forgetDebrisSuits(DebrisField& field, std::span<std::uint64_t const> agent_ids);
```

`src/unbound/render/debris_worker.hpp`, `DebrisWorker`:

```cpp
    /// \brief Drops the remembered suits of `agent_ids`, so the next `update` spawns nothing for
    ///   them. Stepped, in-flight and pending pieces are unchanged; an unknown id is ignored.
    void forget(std::span<std::uint64_t const> agent_ids);
```

`src/unbound/render/jet_trail.hpp`:

```cpp
/// \brief Removes every trail, open or closed, of the agents in `agent_ids`; the rest keep their
///   order. `frame_ns` and `frame` are unchanged; an id with no trail is ignored.
void dropAgentJetTrails(JetTrailField& field, std::span<std::uint64_t const> agent_ids);
```

`src/unbound/app/overlay_geometry.hpp`, `OverlayBeamGeometry`, last field:

```cpp
    std::uint64_t deployable_id = 0;  ///< the turret's `spawn.id` (turret beams; 0 for agent beams)
```

`turretBeamGeometry`'s Doxygen names it, and so does the `turret_beams` paragraph of `buildWorldOverlayParts`.
`assembleOverlays`' `\detail` gains: "A `parts->agent_beams` entry whose `owner_id` is the `spawn.agent_id` of a `scene.withheld_agents` entry, and a `parts->turret_beams` entry whose `deployable_id` is in `scene.withheld_deployables`, are left out. `frame_part`'s own beams are never left out."

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` on `feature/spectating` at 6118dad26:

| Changed header | Target | Dependents |
|---|---|---|
| `render/renderer_api.hpp` | `//src/unbound/render:api` | 311 |
| `render/debris.hpp` | `//src/unbound/render:debris` | 43 |
| `app/overlay_geometry.hpp` | `//src/unbound/app:overlay_geometry` | 30 |
| `render/debris_worker.hpp` | `//src/unbound/render:debris_worker` | 24 |
| `shell/frame_scene.hpp` | `//src/unbound/shell:frame_scene` | 23 |
| `render/jet_trail.hpp` | `//src/unbound/render:jet_trail` | 20 |
| `app/world_overlays.hpp` (Doxygen) | `//src/unbound/app:world_overlays` | 20 |
| `render/renderer.hpp` | `//src/unbound/render:backend_2d` | 19 |

`renderer_api.hpp` is edited once, in step 1, with two additive fields.
The plan touches about 23 files in render, shell and app, more than usual, but most edits are a few lines; expect 60 to 90 coder turns.

### Derived data

No snapshot, wire, sim, HUD file or stored data changes. No existing expected test value changes.

## Acceptance criteria

1. In a frame with `watcher`, `scene.withheld_agents` holds exactly the view's other agents missing from `scene.bots`, and `scene.withheld_deployables` the ids of the view's deployables missing from `scene.deployables`. Without `watcher` both are empty.
2. A suit remembered from the last frame and withheld in this one spawns no debris piece, on the drawing thread and through the worker. A suit that is gone and not withheld spawns its pieces as before.
3. No jet trail segment of a withheld agent is drawn.
4. A flag carried by a withheld agent has a holder in both backends; `findHolder` and `findFlagHolder` no longer exist (reviewer greps).
5. The assembled overlays hold no beam of a withheld agent or a withheld turret, and every other beam unchanged.
6. With both withheld lists empty every changed function behaves as before.
7. `bazel test //...` is green.

## Test contract

- **`withheldFromWatcher`:** a mix of team-mate, enemy with no entry, with zero quarters and with one quarter; shown and not-shown deployables; empty inputs. Relation: the result and what `filterSceneForWatcher` keeps partition each input list.
- **`buildFrameScene`:** a withheld agent with `prev_position` different from `position` and `agent_frac` 0.5 ends at the same position as the same agent given in `bots`; it is not in `agents`.
- **`flagHolderOf`:** ego with a body; ego without a body whose id matches (not returned); a drawn agent; a withheld agent; an id nobody has.
- **`forgetDebrisSuits` and `DebrisWorker::forget`** (with `waitIdle()`): two suits remembered, one forgotten, both missing in the next update: pieces only of the other. Existing pieces survive. Unknown id and empty span change nothing. An agent forgotten, then drawn again, then missing without being forgotten, shatters.
- **`dropAgentJetTrails`:** two agents with open and closed trails; only the named agent's go; unknown id and empty span change nothing.
- **`turretBeamGeometry`:** `deployable_id` equals the turret's `spawn.id`.
- **`assembleOverlays`:** agent beams of a withheld and a drawn owner; turret beams of a withheld and a shown turret of the same owner (only the withheld one goes); a `frame_part` beam survives; with empty lists the result equals the one before.
- **`assembleFrame`:** acceptance 1 with and without `watcher`.
- **Smoke:** a death-cam frame of a team-1 player with one unknown enemy that carries the team-1 flag and has its laser on. Through `assembleFrame`, `buildAssembledScene`, `forgetDebrisSuits` plus `updateDebrisField` (the enemy was a suit of the frame before) and `assembleOverlays`: the enemy is not in `scene.agents`, no debris piece exists, its beam is absent, and `flagHolderOf` finds it.
- **Must not be tested:** private renderer state, piece counts per suit, trail lifetimes.

## Playtest steps

None new. This plan replaces the "Correct" and "Wrong" lines of K2c's `P-SPEC-01` (same settings and actions):

- **Correct:**
  - An enemy body shows only inside the own flag stand's range or while it still carries an information bar.
  - Enemy discs and their blasts far from the own base are not drawn.
  - Your own rounds of the life just lost stay drawn.
  - No body pops in or out while it stands still inside the own base's range.
  - Your own flag stays visible in the hands of an enemy whose body is hidden.
- **Wrong:** every enemy visible from the top view; your own rounds missing; suits falling to pieces where nobody died; jet trails or laser beams that start at nothing.

## Sequencing

Start from `feature/spectating` with K2c merged.

1. `renderer_api.hpp`: the two `FrameScene` fields. Build `//src/unbound/render/...`.
2. `render/flag_holder.hpp/.cpp` and its target; both backends and `drawFlagSlices` use it; delete the two copies. Build and test `//src/unbound/render/...`.
3. `debris`, `debris_worker` and `jet_trail` functions, then their calls in `renderer3d_impl.cpp`. Build and test `//src/unbound/render/...`.
4. `watcher_filter` (`withheldFromWatcher`), `frame_scene` and `frame_assembly`. Build and test `//src/unbound/shell/...`.
5. `overlay_geometry` and `world_overlays`. Build and test `//src/unbound/app/...`, then `bazel build //...` and `bazel test //...`.

Each step builds on its own.

## Out of scope / follow-ups

- Rubber patches of unknown explosions (K2c's follow-up).

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief` and `\pre` on every new function.
- [x] No new number.
- [x] Every "Current state" claim is cited from code read at 6118dad26 and 4a03361ef.
- [x] No geometric premise; no probe needed.
- [x] Playtest: one step amended, none added.
- [x] New edges stay inside `render`, `shell` and `app` or already exist (`shell` and `app` on `render:api`).
- [x] Blast radius filled; the 311-dependent header is a step of its own.
- [x] No sim change.
- [x] Open questions empty.
