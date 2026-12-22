# PLAN-spectating-team-watcher: a team watcher sees only what its team knows and follows only its team

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md: "spectator: ... only see the things your team knows of"
Concept sources: guidance/unbound - hud.csv row "minimap: freely scaleble, same view as spectator top-view but ofc. only known objects are shown."; runway `PLAN-RUNWAY-spectating.md` decisions D4 (every camera filtered; follow only the own team), D5 (known enemy: at least one information quarter), D6 (enemy list hidden), D7 (kill-cam and highlights stay see-all), D12.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A player whose team is still playing while it watches must not learn more than its team knows. Such a player is:
- dead under the death cam;
- or a shootout player waiting for its turn.

Today every enemy body, round, explosion and deployable is drawn for it, in every camera; only nameplates, markers and minimap agents follow knowledge.

With this plan, in those frames:
- an enemy body, round, ended-round trail, deployable or explosion the team does not know of is not drawn, in 3D or 2D, and not on the minimap;
- the spectator cameras follow only the own team;
- the enemy team's player list is not drawn.

## Scope

- In:
  - The team-watcher frame predicate.
  - The scene filter (bots, projectiles, ended rounds, deployables, explosions; the minimap source with them).
  - Stepping round knowledge each frame through a new `FrameInputs` hook.
  - Spectator targets limited to the own team.
  - Spectator rows limited to the own team, and `player_list` elements of another numbered team disabled.
- Out:
  - Sounds (K3).
  - Rubber patches (`FrameScene::rubber_patches`), which stay drawn: follow-up in "Out of scope".
  - What the renderer and the overlay worker draw past the scene lists: debris of a body the filter hides, its jet trails, wrist and turret beams, and the flag a hidden enemy carries (its pose needs the hidden body). `PLAN-spectating-watcher-withheld.md` (K2d), the next piece, handles all of them; this plan merges without them.
  - Flags and flag markers (public match information): this plan filters none, K2d keeps a hidden enemy's carried flag drawn.
  - Projectile streaks, which fade out by themselves, and voice timers after a team change (the player heard the calls itself).
  - Kill-cam, highlights and replays, which stay see-all (D7; any playback has no round knowledge).
  - Server-side knowledge (runway follow-up).

## Current state (read at a74a940bb on `feature/spectating`)

**Who watches with a side:**
- `kinematics/knowledge.hpp:21` `knowledgeSideFor` gives a numbered team its side whatever `has_body`.
- `app/local_knowledge.hpp` `updateLocalKnowledge` returns the side's `TeamKnowledge const*` outside any playback, and nullptr in a live playback (kill-cam, highlight, a `k_watching` spectator's live view).
- A `k_watching` player is on `k_spectator_team` (`session/session_agent.hpp:31`), so it has no side.
- The team watchers are therefore:
  - a player under the death cam (`DeathState::death_cam_posed`; its own-view phase shows the player HUD);
  - a `ui::BodilessKind::k_waiting_turn` shootout player (`ui/bodiless_kind.hpp:17`).
- Both set `AssemblyState::spectator_hud_active` (`shell/frame_assembly.cpp:128-131`).

**How knowledge reaches the frame:**
- `src/unbound/shell/frame_inputs.hpp:172` `KnowledgeFor` and `FrameInputs::knowledge` / `knowledge_for` (lines 259-269).
- `src/unbound/shell/shell.cpp:821-823` replaces `m_frame_in.knowledge` with `(*m_in.knowledge_for)(knowledgePovAgent(...))` after the spectator camera's step.
- `src/unbound/app/main.cpp:1501-1506` builds `knowledge_for` over `updateLocalKnowledge`.

**The scene fill** (`src/unbound/shell/frame_assembly.cpp`):
- lines 347-358: `state.overview_agents` (ego in world, then `bots`) and `buildOverviewFrame(OverviewSource{agents, *view.projectiles, *view.explosions, flags, tick, viewer, in.knowledge, *view.ended_rounds}, map)`;
- lines 446-470: `scene.bots = bots`, `scene.knowledge = in.knowledge`, `scene.projectiles`, `scene.explosions`, `scene.deployables` and `scene.ended_rounds` copied from the view.
- `overview/overview.hpp:164` already drops an agent with `infoFor(...) = {0, *}` when knowledge is set.

**Lookups:**
- `unbound/kinematics/knowledge.hpp` (`//unbound/kinematics:knowledge`): `isKnowledgeSubject` (line 34) and `infoFor` (line 44).
- `unbound/kinematics/round_knowledge.hpp` (`//unbound/kinematics:round_knowledge`, K1): `roundShown`, `endedRoundShown`, `deployableShown`, `explosionShown(knowledge, projectile_id)`.

**Spectator targets** (`src/unbound/shell/cameras.cpp:238-242`):
- `refillSpectatorTargets` assigns `*view.others`, plus the ego in debug spectate.
- `spectatorTargets` feeds every follow path: the queued keys and team steps, cycling, the click pick (`applySpectatorCommands`, `cameras.cpp:543`), the camera step and the follow after a death (`cameras.cpp:599`, `shell.cpp:805`), and `AssemblyState::spectator_targets`.
- `followFromHud` (`cameras.cpp:469`) flies to any id; the camera step finds it only among the targets.

**The spectator rows:**
- built in `assembleFrame` with `ui::buildSpectatorRows(row_agents, roster, stats, flags, followed, previous)`, where each row's `team` is the stats row's `team_id`, else the agent's;
- `player_list` elements with team `t` draw the rows of team `t` (`render::rowsForTeam`), with team 0 drawing every row.

**After H1b**, `AssemblyState::drawn_layout` is `resolveFollowLayout(activeHudLayout(...), followed_team)`. It is rebuilt when its key (source address, `layouts_generation`, `followed_team`) changes.

**After K2a and K2b:**
- `Explosion::projectile_id` is set;
- `app::updateLocalRoundKnowledge(LocalRoundKnowledge*, SessionView const&, TeamKnowledge const*)` (`//src/unbound/app:local_round_knowledge`) returns the frame's `RoundKnowledge const*`, or null for null agents.

## Design

1. **Round knowledge in the frame.**
   - `frame_inputs.hpp` gains `using RoundKnowledgeFor = std::function<RoundKnowledge const*(TeamKnowledge const* agents)>;`, plus `FrameInputs::round_knowledge` (`RoundKnowledge const*`, null) and `FrameInputs::round_knowledge_for` (`RoundKnowledgeFor const*`, null).
   - `shell.cpp`, right after the `knowledge_for` call: when `m_in.round_knowledge_for` is set, `m_frame_in.round_knowledge = (*m_in.round_knowledge_for)(m_frame_in.knowledge)`.
   - `main.cpp` owns one `app::LocalRoundKnowledge` and builds `round_knowledge_for` as `updateLocalRoundKnowledge(&local_round_knowledge, *view, view->replay_playback.active ? nullptr : agents)`.

   So round knowledge is stepped every frame that has a side outside any playback: players too, which keeps it warm for the moment they die. It is null in any playback.
2. **The team-watcher predicate**, in `assembleFrame`: `watcher = state.spectator_hud_active && !cameras.debug_spectate && in.knowledge != nullptr && in.round_knowledge != nullptr`. The watcher's team is `in.knowledge->side.team_id`.
3. **The filter**, new leaf `src/unbound/shell/watcher_filter.hpp/.cpp`. Target `//src/unbound/shell:watcher_filter`, deps:
   - `//unbound/kinematics:knowledge` and `//unbound/kinematics:round_knowledge`;
   - `//unbound/state:agent`, `:projectile`, `:ended_round`, `:deployable`, `:explosion`, `:knowledge` and `:round_knowledge`.

   It holds `agentShownToWatcher` and `filterSceneForWatcher`, sketched below.
4. **`assembleFrame` with `watcher`:**
   - It applies `filterSceneForWatcher` to the scene's `bots`, `projectiles`, `ended_rounds`, `deployables` and `explosions` after they are copied from the view (and after the debug-spectate ego append, which cannot happen with `watcher`).
   - `state.overview_agents` gets the same agent filter. The overview frame is built from the filtered projectiles, explosions and ended rounds, so the minimap shows only what the scene shows.
   - `scene.knowledge` stays `in.knowledge`.
5. **Rows and lists** with `watcher` and a numbered watcher team `w`:
   - rows whose `team != w` are erased after `buildSpectatorRows`;
   - in `drawn_layout`, every enabled `player_list` element whose `team` is a numbered team other than `w` (1..`render::k_hud_max_team`) is disabled.

   The H1b cache key gains `std::optional<std::uint8_t> drawn_watcher_team` (`w` with `watcher`, else nullopt). A team-0 list then shows only the own team's rows, through the row filter.
6. **Own-team targets.** `refillSpectatorTargets`: when `!state.debug_spectate`, `!view.replay_playback.active` and `view.local.server_team` is in 1..`k_max_teams`, keep only agents with `spawn.team_id == view.local.server_team`.
   - This covers team keys, cycling, the click pick, the follow after a death and HUD follows, since the camera step only finds targets.
   - A kill-cam or highlight (a playback) keeps every agent (D7).
   - A `k_watching` spectator (`k_spectator_team`) keeps every agent.

### Public API sketch

`src/unbound/shell/watcher_filter.hpp` (new):

```cpp
/// \brief Whether a team watcher whose agent knowledge is `agents` sees `agent`'s body.
/// \detail True when `!isKnowledgeSubject(agents.side, agent)` (team-mate, self) or
///   `infoFor(agents, agent)->quarters >= 1` (D5: at least one information bar); false for a
///   subject with no entry or zero quarters. Pure.
[[nodiscard]] bool agentShownToWatcher(TeamKnowledge const& agents, PlayerState const& agent);

/// \brief Erases from each list what a team watcher of `agents.side` does not know of.
/// \pre `rounds.side == agents.side`; every pointer non-null.
/// \detail Keeps, in order: `bots` with agentShownToWatcher; `projectiles` with
///   `roundShown(rounds, p)`; `ended_rounds` with `endedRoundShown`; `deployables` with
///   `deployableShown`; `explosions` with `explosionShown(rounds, e.projectile_id)` (an explosion
///   the round knowledge never saw is erased). Erases nothing else and reorders nothing. Pure on
///   its inputs.
void filterSceneForWatcher(TeamKnowledge const& agents, RoundKnowledge const& rounds,
                           std::vector<PlayerState>* bots,
                           std::vector<ProjectileState>* projectiles,
                           std::vector<EndedRound>* ended_rounds,
                           std::vector<DeployableState>* deployables,
                           std::vector<Explosion>* explosions);
```

`src/unbound/shell/frame_inputs.hpp`:

```cpp
/// \brief The app's round-knowledge step for the frame's agent knowledge, returning the frame's
///   round knowledge or null (no side, or any playback). Type-erased for the same reason as
///   KnowledgeFor.
using RoundKnowledgeFor = std::function<RoundKnowledge const*(TeamKnowledge const* agents)>;

// FrameInputs:
    /// The frame's knowledge of enemy rounds, deployables and explosions, or null: set by
    /// stepShell from `round_knowledge_for` right after `knowledge_for`. Non-null only with a
    /// side outside any playback.
    RoundKnowledge const* round_knowledge = nullptr;
    /// When non-null, stepShell calls it once per frame with the frame's (replaced) `knowledge`
    /// and stores the result in `round_knowledge`. App-owned; non-owning.
    RoundKnowledgeFor const* round_knowledge_for = nullptr;
```

`src/unbound/shell/cameras.hpp`, `spectatorTargets`' `\brief` becomes: "The agents the spectator cameras step, cycle and follow: `*view.others`; while not `state.debug_spectate`, not in a playback (`view.replay_playback.active` false) and `view.local.server_team` in 1..k_max_teams, only those whose `spawn.team_id` equals it; plus the ego's `view.local.state` appended last while `state.debug_spectate` is on and the ego has a body."

`assembleFrame`'s `\detail` gains a paragraph:

```text
///   Team watcher: `watcher` = spectator_hud_active && !cameras.debug_spectate && in.knowledge
///   && in.round_knowledge. With it, filterSceneForWatcher(*in.knowledge, *in.round_knowledge)
///   applies to scene.bots, scene.projectiles, scene.ended_rounds, scene.deployables and
///   scene.explosions; overview_agents keep only agentShownToWatcher agents and the overview frame
///   is built from the filtered projectiles, explosions and ended rounds; with a numbered watcher
///   team w (in.knowledge->side.team_id in 1..k_max_teams) spectator_rows keep only rows of team
///   w, and drawn_layout disables every enabled player_list element of a numbered team other
///   than w (the drawn layout's key includes w).
```

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` on `feature/spectating` at a74a940bb:

| Changed header | Target | Dependents |
|---|---|---|
| `shell/watcher_filter.hpp` (new) | `//src/unbound/shell:watcher_filter` | 0 before this plan |
| `shell/frame_inputs.hpp` | `//src/unbound/shell:frame_inputs` | 37 |
| `shell/cameras.hpp` (Doxygen) | `//src/unbound/shell:cameras` | 28 |
| `shell/frame_assembly.hpp` | `//src/unbound/shell:frame_assembly` | 16 |

Files:
- `watcher_filter.hpp` and `.cpp` (new);
- `shell/BUILD.bazel`;
- `frame_inputs.hpp`;
- `shell.cpp`;
- `cameras.hpp` and `.cpp`;
- `frame_assembly.hpp` and `.cpp`;
- `app/main.cpp` and `app/BUILD.bazel`.

That is 11 files in two modules (shell, app), about 90 to 120 coder turns.

### Derived data

- No hud file, snapshot or sim change.
- Tests that assert `spectatorTargets` returns every agent for a numbered-team bodiless viewer outside playback change with the new contract. So do `frame_assembly_test` cases that build such a frame and expect enemy rows. The coder lists them under "Tests I rewrote or deleted".

## Acceptance criteria

1. **Body filter.** In a frame with `watcher`, an enemy agent with `infoFor(...).quarters == 0` is in neither `scene.bots` nor `state.overview_agents`. With quarters 1 it is in both, and a team-mate always is. This holds for a numbered side in a ctf match and for the shootout `k_waiting_turn` case.
2. **Rounds and the minimap.** With `watcher`, enemy rounds, ended rounds, deployables and explosions that `roundShown` / `endedRoundShown` / `deployableShown` / `explosionShown` reject are not in the scene. Nor are they in the overview frame's rounds, beams or blasts.
3. **Who is not filtered.** Without `watcher` (playing with a body in own view, a `k_watching` spectator, a kill-cam, a highlight, a replay, debug spectate) the scene lists equal the view's, as today.
4. **Targets and rows.** For a team-1 bodiless viewer outside playback, `spectatorTargets` holds only team-1 agents, and a team-2 HUD follow request never becomes the follow. Under a kill-cam (playback active) it holds every agent.
5. **Enemy list.** With `watcher` on team 1, `drawn_layout`'s `player_list team=2` element is disabled, and `spectator_rows` hold no team-2 row.
6. `round_knowledge_for` is called once per stepped frame after `knowledge_for`, and gets null agents' result in any playback (reviewer reads `shell.cpp` and `main.cpp`).
7. `bazel test //...` is green.

## Test contract

- **`agentShownToWatcher`:**
  - team-mate;
  - self on a teamless side;
  - enemy with no entry;
  - enemy with zero quarters;
  - enemy with one quarter;
  - enemy tracked (`tracked_until` past `updated_at`).
- **`filterSceneForWatcher`:**
  - each list with a mix of shown and not-shown entries keeps exactly the shown ones in their order;
  - an explosion whose `projectile_id` has no entry is erased;
  - an own-team explosion with a non-subject entry is kept;
  - empty lists stay empty.
- **`spectatorTargets`:**
  - numbered-team bodiless outside playback (filtered);
  - the same during a kill-cam (`replay_playback.active`, unfiltered);
  - `k_spectator_team` (unfiltered);
  - debug spectate (unfiltered, ego appended);
  - team 0 (unfiltered).
- **`assembleFrame`** (the existing fixture):
  - acceptance 1 to 5, one case each, with a hand-built `TeamKnowledge` and `RoundKnowledge` in `FrameInputs`;
  - without `watcher`, the scene lists equal the view's.
- **Smoke:**
  - A death-cam frame of a team-1 player in a ctf match with one enemy outside every detection sphere and unknown, one known enemy, and an enemy disc flying toward a teammate.
  - The scene holds the known enemy and not the unknown one.
  - The disc is absent while outside the spheres and present once inside, stepping `updateLocalRoundKnowledge` per frame as `main.cpp` does.
- **Must not be tested:** sphere radii and quarter thresholds beyond "0 hides, 1 shows"; the cache key's member values (assert the drawn layout instead).

## Playtest steps

`P-SPEC-01`, death cam. Play it once K2d is merged, with that plan's "Correct" and "Wrong" lines.
- **Settings:** `./play --host` with `game_mode = ctf` on `dangerous_crossing_ta`, `bots = 4` and `bot_team = 2` (every bot an enemy), and the local player on team 1.
- **Do:** die near the enemy base and watch the death cam rise to the top view.
- **Correct:**
  - An enemy body shows only inside the own flag stand's range or while it still carries an information bar.
  - Enemy discs and their blasts far from the own base are not drawn.
  - Your own rounds of the life just lost stay drawn.
  - No body pops in or out while it stands still inside the own base's range.
- **Wrong:** every enemy visible from the top view; or your own rounds missing.

`P-SPEC-02`, shootout wait.
- **Settings:**
  - Two clients: `./play --host` with `game_mode = shootout`, and a second `./play --connect 127.0.0.1` (bots sit out of shootout lines).
  - Host on team 1, joiner on team 2.
- **Do:** let the joiner kill the host in a round, then on the host press the team step keys and click the joiner's body in free fly.
- **Correct:** the host's camera never follows the joiner, the team-2 list is not on screen, and the joiner's body is drawn only while it carries an information bar.
- **Wrong:** a team step or click lands on the joiner, or the team-2 list shows.

These supersede no existing step (`main` has no `P-SPEC` steps).

## Sequencing

1. `shell/watcher_filter.hpp/.cpp` and its `cc_library`. Build `//src/unbound/shell:watcher_filter`.
2. `frame_inputs.hpp` (type and members) and the call in `shell.cpp`. Build `//src/unbound/shell/...`.
3. `cameras.hpp/.cpp`: own-team targets. Build and test `//src/unbound/shell/...`.
4. `frame_assembly.hpp/.cpp`: the predicate, the filter, rows, the drawn layout's key and the disabled lists. Add `:watcher_filter` to `:frame_assembly`'s deps. Build and test `//src/unbound/shell/...`.
5. `app/main.cpp`: `LocalRoundKnowledge`, `round_knowledge_for` and the `FrameInputs` field. Add `:local_round_knowledge` to the app binary's deps. `bazel build //...`, then `bazel test //...`.

Each step builds on its own.
It needs H1b (the drawn layout), K2a and K2b merged. Run it after H1c, because H1b, H1c and K2c all edit `frame_assembly.cpp`, `shell.cpp` and `main.cpp`.

## Out of scope / follow-ups

- Rubber patches of unknown enemy explosions stay drawn. A `RubberPatch` has the explosion's position, weapon and tick but no id. Filtering it needs `projectile_id` on `RubberPatch`, another snapshot change. The orchestrator files an issue at the merge if the playtest notices it.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief` and `\pre` on every new function.
- [x] No new number; thresholds come from D5 and K1.
- [x] Every "Current state" claim is cited from code read at a74a940bb; H1b, K2a and K2b are cited from their ready plans.
- [x] No geometric premise beyond K1's tested spheres.
- [x] Playtest steps are absolute and take `P-SPEC-01` and `P-SPEC-02` (the runway's ID rule); they name no superseded step.
- [x] New edges `shell:watcher_filter -> kinematics:*` and `state:*` are allowed (`scripts/dependency_rules.txt`: `shell -> kinematics`, `shell -> state`; `app -> *`).
- [x] Blast radius filled; no header over 37 dependents.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
