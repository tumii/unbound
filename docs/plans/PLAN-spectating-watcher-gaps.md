# PLAN-spectating-watcher-gaps: knowledge survives the kill-cam and the respawn, teamless watchers follow nobody, the spawn map is filtered

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md: "spectator: ... only see the things your team knows of"
Concept sources: runway `PLAN-RUNWAY-spectating.md` decisions D4 (a team watcher is filtered in every camera and follows only its own team), D5, D6 (no enemy list), D12 (a deployable, once known, stays known until destroyed); guidance/unbound - hud.csv row "minimap: ... only known objects are shown."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

Four gaps of the team watcher filter (K2c) close:

1. A turret or mine the side found earlier stays drawn in the death cam, also after a kill-cam and, on a joining client, after the respawn that follows a death.
2. In a teamless mode a dead player follows nobody and its HUD list shows only itself.
3. The first frame of a death cam is filtered.
4. The spawn map of a player without a live body shows only the enemy rounds and blasts its side knows of.

## Scope

- In: `SessionView::world_epoch`; `updateLocalRoundKnowledge` pausing instead of forgetting; one rule for the local side; spectator targets and rows of a teamless watcher; the watcher predicate in `assembleFrame`, handed out in `FrameAssembly::watcher`.
- Out:
  - The minimap and spawn map of a living player, which show every round as before.
  - Agent knowledge (`KnowledgeTracker`), which starts over when the world tick goes back, unchanged.
  - Sounds (K3), debris, trails and beams (K2d).

## Current state (read at 402cd6c05 on `feature/spectating`)

**Why round knowledge is lost**
- `app/main.cpp` `round_knowledge_for` passes null during any playback, and `updateLocalRoundKnowledge` (`app/local_round_knowledge.cpp`) then sets `*state = LocalRoundKnowledge{}`.
- It also starts over when `view.round_epoch` changes. `SessionViewBuilder::resetRoundsAbove` (called by `session/live_spool.cpp` on the return to live) and `resetRounds` in `session/client_session.cpp` for every Welcome, an ordinary respawn's included, both change it. A dead player has a new, held body in the death cam (`shell/death.hpp` `spawnHeld`), so on a joiner this happens under the death cam.
- It starts over when `view.world_tick` goes back too, and so does `visibility::stepRoundKnowledge` when `world.tick < prev.updated_at`. A Welcome carries the server's tick, which may lie before the client's predicted one.
- `round_epoch` must keep changing at all these moments: the renderers drop trails and debris on it.
- Deployable ids are minted from `WorldState::next_deployable_id` and are unique within one world.

**Callers of `SessionViewBuilder::resetRounds`:** `client_session.cpp` (a map about to change, line 336; the first Welcome, 398; a later Welcome, 787, with `was_reconnect` and `was_map_change` in scope), `host_session.cpp` (403, `outcome.world_rebuilt`), `local_session.cpp` (394, `refresh_after_rebuild`), `session_feed.cpp` (416, a playback's jump).

**Teamless modes**
- `knowledgeSideFor` (`unbound/kinematics/knowledge.hpp`) gives team 0 a side only with a body. A dead teamless player has its held body for most of the death cam, but in the frames before it is made there is no side and nothing is filtered.
- `refillSpectatorTargets` (`shell/cameras.cpp`) filters numbered teams only, and `assembleFrame` erases rows only for a numbered watcher team.
- `SessionView::team_count` is 0 exactly in teamless modes. A player who chose to watch is on `k_spectator_team`, not on team 0. `LocalPlayerView::agent_id` is set with or without a body once the player has an id.

**The predicate** (`shell/frame_assembly.cpp`): `watcher = state.spectator_hud_active && !cameras.debug_spectate && in.knowledge && in.round_knowledge`.
- `spectator_hud_active` is set in `beginAssemblyFrame`, before `updateDeath` starts a death cam. `death.death_cam_posed` is set again after `updateDeath`, and `assembleFrame` receives `death`.
- On the spawn screen (`AppMode::k_birds_eye_select_spawn`) the renderers draw no agents, rounds or blasts of the world (`sceneShowsWorldState` is false). `drawOverviewSymbols3d` (`render/renderer3d_impl.cpp`) draws the overview frame's `agents`, `shots` and `blasts`. `buildOverviewFrame` already drops unknown agents; the shots and blasts are unfiltered because `watcher` is false there.

## Design

1. **World epoch.** `SessionView::world_epoch` changes only when the world itself is replaced: ids and the clock may restart. `SessionViewBuilder::resetWorld()` is `resetRounds()` plus the increment. Use it in `client_session.cpp` at 336 and 398, at 787 when `was_reconnect || was_map_change` (otherwise `resetRounds()` stays), in `host_session.cpp` and in `local_session.cpp`. `session_feed.cpp` and `resetRoundsAbove` stay as they are.
2. **Round knowledge pauses.** With null `agents`, `updateLocalRoundKnowledge` returns null and leaves `*state` alone. It starts over only on a new `world_epoch` or another side. A view older than the last stepped one within the same world is stepped as any other: before the step, the held knowledge's `updated_at` is lowered to `view.world_tick`, so `stepRoundKnowledge` does not start over. `stepRoundKnowledge` itself does not change.
   After a pause, entries of rounds and blasts that are gone drop out by their retention, and a known deployable still in the world stays known, because the step looks its old entry up before retention applies.
3. **One rule for the local side.** The new `shell/local_side.hpp` holds it. `updateLocalKnowledge` uses it for its case outside playback, `refillSpectatorTargets` for the targets.
   A teamless player without a body thereby has knowledge on the spawn map too, so `buildOverviewFrame` drops unknown agents there, as it does for a numbered team today.
4. **Targets.** While not `debug_spectate` and with a local side, only agents that are not `isKnowledgeSubject` of it stay. For a numbered team that is the own team, as today. For a teamless side it is nobody, so the camera falls back to free fly and the top view as it does for any empty target list.
5. **Rows.** With `watcher` on a side with team 0, only the row with `agent_id == side.agent_id` stays.
6. **Predicate.** `watcher` = `!cameras.debug_spectate && in.knowledge && in.round_knowledge && (state.spectator_hud_active || death.death_cam_posed || on_spawn_map)`, with `on_spawn_map` = `screen.app_mode == AppMode::k_birds_eye_select_spawn && (!view.local.has_body || spawnHeld(view.local))`. The result goes into `FrameAssembly::watcher`.

### Public API sketch

`src/unbound/shell/session_datums.hpp`, `SessionView`, after `round_epoch` (whose comment also gains "and on every respawn of a joining client and every return from a playback to live"):

```cpp
    /// Changes when the world itself was replaced (map change, reconnect, a rebuilt world): object
    /// ids and the world clock may restart. Unlike `round_epoch` it stays the same across a respawn
    /// and across a kill-cam or any other playback.
    std::uint64_t world_epoch = 0;
```

`src/unbound/session/session_view.hpp`, `SessionViewBuilder`:

```cpp
    /// \brief `resetRounds`, and increments `SessionView::world_epoch`: the world was replaced.
    void resetWorld();
```

`src/unbound/shell/local_side.hpp` (new, header only, target `//src/unbound/shell:local_side`, deps `:session_datums` and `//unbound/kinematics:knowledge`):

```cpp
/// \brief The side whose knowledge limits what the local player sees, or nullopt when nothing does.
/// \detail nullopt during any playback (`view.replay_playback.active`). Otherwise
///   `knowledgeSideFor(has_side_body, local_agent_id, view.local.server_team)` with `has_side_body`
///   = `view.local.has_body`, or true when `view.team_count == 0` and `view.local.agent_id` is set:
///   a teamless player keeps its side while it is dead. A spectator (`k_spectator_team`) has none.
///   Pure.
[[nodiscard]] inline std::optional<KnowledgeSide> localSide(SessionView const& view,
                                                            std::uint64_t local_agent_id);
```

`updateLocalKnowledge`'s Doxygen: outside any playback the side is `localSide(view, local_agent_id)`. Its signature stays.

`src/unbound/app/local_round_knowledge.hpp`: `LocalRoundKnowledge::round_epoch` becomes `world_epoch` ("SessionView::world_epoch of the last step"). `updateLocalRoundKnowledge`'s `\detail` changes to:

```text
/// \detail With `agents` null (no side, or a playback the caller masks): `*state` is unchanged and
///   the result is null, so knowledge gathered before the pause counts after it. Otherwise:
///   1. Start over (`state->held = false`, `passed_explosions` cleared) when `state->held` and
///      (`view.world_epoch != state->world_epoch` or `agents->side != state->knowledge.side`).
///      A new `round_epoch` or an earlier `world_tick` alone does not start over: a view older than
///      the last stepped one is stepped with `state->knowledge.updated_at` lowered to its tick.
```

Steps 2 to 4 stay, with `world_epoch` in place of `round_epoch`.

`src/unbound/shell/cameras.hpp`, `spectatorTargets`' `\brief`: "... `*view.others`; while not `state.debug_spectate` and with a `localSide`, only those that are not `isKnowledgeSubject` of it (the own team; nobody for a teamless player); plus ..." (the ego clause stays).
The local agent id is `view.local.agent_id.value_or(k_ego_agent_id)`, as `main.cpp` passes it to `updateLocalKnowledge`.

`src/unbound/shell/frame_assembly.hpp`, `FrameAssembly`:

```cpp
    /// Whether this frame shows a team watcher's view: only what its side knows of.
    bool watcher = false;
```

`assembleFrame`'s team-watcher paragraph takes the predicate of Design 6 and the row rule of Design 5.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` on `feature/spectating` at 402cd6c05:

| Changed header | Target | Dependents |
|---|---|---|
| `shell/session_datums.hpp` | `//src/unbound/shell:session_datums` | 140 |
| `session/session_view.hpp` | `//src/unbound/session:session_view` | 68 |
| `shell/cameras.hpp` (Doxygen) | `//src/unbound/shell:cameras` | 29 |
| `app/local_round_knowledge.hpp` | `//src/unbound/app:local_round_knowledge` | 13 |
| `app/local_knowledge.hpp` (Doxygen) | `//src/unbound/app:local_knowledge` | 12 |
| `shell/local_side.hpp` (new) | `//src/unbound/shell:local_side` | 0 |

About 17 files in three modules (session, shell, app), most with edits of a few lines; `session_datums.hpp` is edited once, in step 1. Expect 60 to 90 coder turns.

### Derived data

- No wire, snapshot, sim or file change.
- Tests that change with the contract: `local_round_knowledge_test.cc` (null agents, a new `round_epoch` and an earlier tick no longer start over) and `cameras_test.cc` `ASpectatorAndATeamlessPlayerKeepEveryAgent` (the teamless half). The coder lists them under "Tests I rewrote or deleted".

## Acceptance criteria

1. A deployable known before a pause (null `agents`), a new `round_epoch` or an earlier `world_tick` is known after it while it is still in the world; it is not after a new `world_epoch`.
2. `world_epoch` changes on a map change, a reconnect and a rebuilt world, and not on a joiner's respawn or a return from a playback; `round_epoch` changes at all the moments it does today.
3. For a teamless player outside playback, with or without a body, `spectatorTargets` is empty; for a `k_spectator_team` player, in a playback and with debug spectate it is as before.
4. With `watcher` on a teamless side, `spectator_rows` holds at most the player's own row.
5. With `death.death_cam_posed` true and `spectator_hud_active` false, the scene is filtered.
6. On the spawn map without a live body, the overview frame's shots and blasts hold only what the round knowledge shows; with a live body they hold all, as before.
7. `bazel test //...` is green.

## Test contract

- **`localSide`:** numbered team with and without a body; team 0 with a body; team 0 without a body in a teamless mode with and without an agent id; team 0 without a body where `team_count > 0` (nullopt); `k_spectator_team`; an active playback.
- **`SessionViewBuilder`:** `resetWorld` raises both epochs, `resetRounds` and `resetRoundsAbove` only `round_epoch`.
- **`publishLiveOrSpooled`:** entering and leaving a kill-cam publishes a new `round_epoch` and the same `world_epoch`.
- **`updateLocalRoundKnowledge`:** acceptance 1, each case alone; a deployable destroyed during the pause has no entry once the retention has passed; an unknown one stays unknown; another side starts over; the result is null while `agents` is null and equals the state's knowledge after.
- **`updateLocalKnowledge`:** a dead teamless player without a body gets knowledge of side `{0, id}`.
- **`spectatorTargets`, `assembleFrame`:** acceptance 3 to 6; `FrameAssembly::watcher` equals the predicate for a living player, the death cam, the shootout wait, the spawn map with and without a live body, a playback and debug spectate.
- **Smoke:** a joiner on a loopback host sees an enemy turret inside a detection sphere, leaves it, dies and respawns held: the view's `world_epoch` is unchanged and, stepping `updateLocalRoundKnowledge` per view as `main.cpp` does with a null-agents stretch in between, `deployableShown` stays true.
- **Must not be tested:** epoch values (only whether they change), retention length.

## Playtest steps

None: the test contract covers every criterion.

## Sequencing

Run after K2d (both edit `frame_assembly.cpp`) and before K3 (it reads `FrameAssembly::watcher`).

1. `session_datums.hpp` (`world_epoch`) and `SessionViewBuilder::resetWorld`; the callers in the client, host and local sessions. Build and test `//src/unbound/session/...`.
2. `shell/local_side.hpp`; `updateLocalKnowledge` and `refillSpectatorTargets` use it. Build and test `//src/unbound/shell/...` and `//src/unbound/app/...`.
3. `local_round_knowledge.hpp/.cpp`. Build and test `//src/unbound/app/...`.
4. `frame_assembly.hpp/.cpp`: the predicate, the row rule and `FrameAssembly::watcher`. `bazel build //...`, `bazel test //...`.

Each step builds on its own.

## Out of scope / follow-ups

- A joiner's Welcome may also start the agent knowledge over (`KnowledgeTracker::startsOver` on an earlier tick), which would empty the information bars at each respawn. Not measured; the orchestrator files an issue.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief` on every new function; no new precondition.
- [x] No new number.
- [x] Every "Current state" claim is cited from code read at 402cd6c05. That a Welcome's tick lies before the predicted one is not measured; the design holds either way.
- [x] No geometric premise; no probe needed.
- [x] New edge `shell:local_side -> kinematics:knowledge` is allowed (`shell -> kinematics`); `app -> *`.
- [x] Blast radius filled; the 140-dependent header is in step 1.
- [x] No sim change.
- [x] Open questions empty.
