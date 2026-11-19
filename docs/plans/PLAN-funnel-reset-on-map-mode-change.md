# PLAN-funnel-reset-on-map-mode-change: a map change restarts the funnel, a mode change keeps the team

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-18.md ("mapchange or mode change does NOT automatically reset the spawn funnel, impossible spawning location is set, sometimes ego directly spawns ... -> make sure on map reset, you start at the beginning of the spawn funnel, on mode reset, your team stays, but no loadout or spawn is picked.")
Concept sources: guidance/unbound - menus.csv (spawn screen and loadout flow; no row on map changes). No deviation file.
Depends on: PLAN-mode-change-keeps-team (the `//unbound/game:mode_change` predicate and the server half). Do not start before it has landed.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After a map change the client still holds the old map's remembered spawn spot, a confirmed loadout and any pending automatic respawn. So the spawn screen shows a spot that does not exist on the new map, and K, M, Escape or a held re-spawn publishes a spawn there at once ("sometimes ego directly spawns"). After this plan:

- a map change starts the funnel from its first step (team), with no spot, no confirmed loadout and no pending respawn;
- a mode change keeps the team where the server keeps it (the shared predicate), and unpicks the role, loadout and spawn.

Local play, the listen host and joined clients all run this shell code.

Decided with the developer: a map change goes back to the team step (team re-picked; re-picking the team the server already has sends no request). A mode change keeps the team when `teamKeptAcrossModeChange` holds. When a map and a mode change arrive together, the map's reset wins, in whichever frame order they arrive.

## Scope

- In: `shell` and `ui` only.
  - A map change (`FrameInputs::map_changed`) resets the join funnel to the team step and forgets every spawn pick and pending respawn. It opens the spawn screen from any screen.
  - A mode change (`LocalPlayerView::mode_changes` advanced) resets the funnel to the team step unless the predicate keeps the team. In either case it unpicks role and loadout, forgets every spawn pick and pending respawn, and opens the spawn screen.
- Out: the server (PLAN-mode-change-keeps-team). The tutorial's own team handling (it re-asserts team and loadout every frame and keeps doing so). Saved loadout rows (`pending_loadout` stays as the preselection; only its confirmation is dropped). Kill-cam presentation.

## Current state

- `shell::beginFunnelFrame` (shell/funnel.hpp:28-62, funnel.cpp:~95-120): on a changed `view.local.mode_changes` it calls `ui::resetFunnelForMode(&join_funnel, view.team_count)` (ui/join_flow.hpp:167: team, role, loadout_confirmed, has_body, watching and auto_pending cleared) and sets `death.had_real_spawn = false`. When the team ends different it resets `remembered_spawn` and `reopen_with_spot` (`forgetSpotOnTeamChange`).
- `shell.cpp` `frameTop` (shell/shell.cpp:~233-262): on `m_in.map_changed` it sets `death.had_real_spawn = false` and resets `killcam_grace_until_ns`. Then `followSessionMap(funnel, screen, view, map_changed)` (funnel.cpp:122) opens the spawn screen only when `app_mode == k_playing`. It never clears `remembered_spawn`, `published_spawn`, `join_funnel.loadout_confirmed`, nor the death module's `awaiting_respawn`, `automatic_respawn_in_flight`, `spawn_release_latched`, `loadout_repick_pending` or `death_respawn_published`.
- With `remembered_spawn` set, these each publish a spawn at that old-map spot:
  - RespawnKey (K) with a remembered spot ("Otherwise, with ui::canRequestSpawn and a remembered spot -> confirmRespawn there", funnel.hpp:133);
  - SpawnScreenExit's `k_confirm` (M/Escape) and ConfirmRememberedSpawn;
  - the death module's held re-spawn.
  The server then places it with `selectSpawn` from those coordinates. That is the stale spot and the "directly spawns".
- `FunnelState` (shell/funnel_state.hpp:44-120) holds the spot fields: `remembered_spawn`, `published_spawn`, `pending_spawn_point` + `have_live_pick`, `reopen_with_spot`, `map_edit_mode`, `spawn_pick_refused`, `spawn_veil_at_ns`. `DeathState` (shell/death.hpp:45-85) holds the respawn fields listed above.
- `openSpawnScreen(DeathState&, ScreenState&, FunnelState&)` (death.hpp:121) ends the start grace, the death zoom and a waiting crater zoom, sets `app_mode = k_birds_eye_select_spawn` and calls `noteSpawnScreenOpened` (live pick, pan and map-edit mode end, exit nag ends, map view reset pending).
- The server keeps teams on a map change (`GameHost::changeMap`, game_host.cpp:683) and after PLAN-mode-change-keeps-team keeps them on a mode change under `teamKeptAcrossModeChange`.
- The client reads the new mode as `view.match.mode` and its life as `rulesFor(view.match.mode).life`, as `ui::isLocalDuelist` does (ui/join_flow.hpp:317). The team count is `view.team_count`.
- Issues touched: ISSUE 26-10-17-16 (the funnel module's interim shape: `\todo` on `beginFunnelFrame`, stays).

## Design

- `ui/join_flow.hpp` (`//src/unbound/ui:join_flow`, 34 dependents). Two pure state updates replace `resetFunnelForMode`:
  - `restartFunnelForMap(JoinFunnel*)`: team, role and loadout_confirmed unset; has_body and auto_pending false; `watching` and `team_count` kept (a deliberate spectator stays one: the server keeps the spectator team across a map change).
  - `resetFunnelForMode(JoinFunnel*, std::uint8_t team_count, bool keep_team)`: team_count set. The team is kept when `keep_team`, else unset. Role and loadout_confirmed are unset; has_body, watching and auto_pending false.
  - `join_flow` gains the dep `//unbound/game:mode_change`.
- `shell/death.hpp/.cpp` (`//src/unbound/shell:death`; `death.hpp` already includes `funnel_state.hpp`, so `funnel_state` cannot name `DeathState`): `forgetSpawnPicks(FunnelState&, DeathState&)` clears every spot field and every pending-respawn field (lists in the API sketch).
- `shell/funnel.hpp/.cpp`:
  - new `restartFunnelForMapChange(FunnelState&, ScreenState&, DeathState&)`: `ui::restartFunnelForMap`, `forgetSpawnPicks`, `team_panel_open = false`, then `openSpawnScreen`;
  - `beginFunnelFrame`'s mode branch: `keep = teamKeptAcrossModeChange(view.match.mode, rulesFor(view.match.mode).life, view.team_count, funnel team)`, where the funnel team is `k_spectator_team` while watching, else `join_funnel.team.value_or(k_spectator_team)`. Then `ui::resetFunnelForMode(&join_funnel, view.team_count, keep)`, `forgetSpawnPicks`, `openSpawnScreen`;
  - `followSessionMap` drops its `map_changed` parameter and branch (the join branch from k_connecting stays).
- `shell/shell.cpp` `frameTop`: on `m_in.map_changed`, call `restartFunnelForMapChange` in place of the two death-field writes, before `followSessionMap(funnel, screen, view)`.
- Frame order stays: `beginFunnelFrame` (mode) runs before the map change in `frameTop`. A map and mode change in one frame end at the team step (the map reset runs second). One in each of two frames ends there too, because the map reset clears the team whichever came first.
- Numbers: none.

### Public API sketch

```cpp
// ui/join_flow.hpp

/// \brief A map change: the funnel starts over at its first step. Unsets team and role, clears
///   loadout_confirmed, has_body and auto_pending; keeps team_count, roles and watching. So
///   joinStage is k_pick_team, or k_watching for a deliberate spectator. Pure state update.
inline void restartFunnelForMap(JoinFunnel* funnel);

/// \brief A mode change: sets team_count. The team is kept when `keep_team` (the caller's
///   `teamKeptAcrossModeChange` over the new mode and the funnel's team), else unset. Unsets the
///   role, clears loadout_confirmed, has_body, watching and auto_pending; `roles` is left to
///   syncModeRoles. So joinStage is k_pick_loadout (or k_pick_role in a mode with roles) with a
///   kept team, else k_pick_team. Pure state update.
/// \pre `keep_team` implies `funnel->team` is set and `teamPlayable(*funnel->team, team_count)`.
inline void resetFunnelForMode(JoinFunnel* funnel, std::uint8_t team_count, bool keep_team);
```

```cpp
// shell/death.hpp

/// \brief Forgets every spawn pick and every pending respawn. In `funnel`: remembered_spawn,
///   published_spawn and spawn_veil_at_ns unset; have_live_pick, reopen_with_spot and
///   map_edit_mode false; spawn_pick_refused k_none. In `death`: awaiting_respawn,
///   automatic_respawn_in_flight, spawn_release_latched, loadout_repick_pending,
///   death_respawn_published and had_real_spawn false; killcam_grace_until_ns unset. Nothing else
///   changes (pending_loadout, its row and loadout_picks stay).
void forgetSpawnPicks(FunnelState& funnel, DeathState& death);
```

```cpp
// shell/funnel.hpp

/// \brief The app loaded another map: the funnel starts over (ui::restartFunnelForMap), every
///   spawn pick and pending respawn is forgotten (forgetSpawnPicks), team_panel_open clears and
///   the spawn screen opens (openSpawnScreen) from whatever screen was up.
/// \detail Afterwards no command publishes a spawn until a team (unless watching), a loadout and
///   a spot have been picked on the new map: RespawnKey, SpawnScreenExit and
///   ConfirmRememberedSpawn find no remembered spot, and the death module has nothing in flight.
void restartFunnelForMapChange(FunnelState& state, ScreenState& screen, DeathState& death);

/// \brief The funnel at the top of a frame, after the session view is read.
/// \detail (Existing text, with the mode sentence replaced by:) A changed
///   LocalPlayerView::mode_changes resets the funnel with ui::resetFunnelForMode(join_funnel,
///   view.team_count, keep), keep = teamKeptAcrossModeChange(view.match.mode,
///   rulesFor(view.match.mode).life, view.team_count, t), where t is k_spectator_team while
///   watching, else the funnel's team (k_spectator_team when none). It then forgets every spawn
///   pick and pending respawn (forgetSpawnPicks) and opens the spawn screen (openSpawnScreen).
void beginFunnelFrame(FunnelState& state, ScreenState& screen, DeathState& death,
                      SessionView const& view, ShellSession const& session);

/// \brief The screen after the session's map is known: from k_connecting, a session info with a
///   map name opens the spawn screen; the map pan ends, team_panel_open and reopen_with_spot
///   clear and the map view reset is pending. Nothing happens otherwise. (A map change in play is
///   restartFunnelForMapChange's.)
void followSessionMap(FunnelState& state, ScreenState& screen, SessionView const& view);
```

### Blast radius

- `ui/join_flow.hpp`: `//src/unbound/ui:join_flow`, 34 dependents. The change is two inline functions and one dep; the old two-argument `resetFunnelForMode` is replaced, and its only non-test caller is `shell/funnel.cpp:105`.
- `shell/death.hpp/.cpp` (`//src/unbound/shell:death`, 15 dependents), `shell/funnel.hpp/.cpp` (`//src/unbound/shell:funnel`, 13), `shell/shell.cpp` (`:shell`, 9).
- Size: 7 files plus 1 BUILD edit, 2 modules (ui, shell), about 60 coder turns.

### Derived data

None: no sim, wire, map or config change.

## Acceptance criteria

- After a frame with `map_changed`, from any `app_mode`:
  - `join_funnel.team` and `role` are unset and `loadout_confirmed` is false;
  - `remembered_spawn` and `published_spawn` are unset;
  - every DeathState respawn field listed for `forgetSpawnPicks` is false or unset;
  - `app_mode` is `k_birds_eye_select_spawn`.
- After a map change, RespawnKey, SpawnScreenExit (M and Escape) and ConfirmRememberedSpawn issue no `SpawnRequest` until a team, a loadout and a spot have been picked.
- After a mode change from ctf to tdm with funnel team 2: team 2 kept, role unset, `loadout_confirmed` false, no remembered spot, spawn screen open. From tdm to ffa: team unset (team step). To duel: team unset.
- A map change and a mode change in the same frame, or in consecutive frames in either order, end with the team unset.
- In a tutorial session the funnel's team and loadout are re-asserted by the existing tutorial branch after a map change (`beginFunnelFrame`), unchanged.
- `followSessionMap` has no `map_changed` parameter; `shell.cpp` calls `restartFunnelForMapChange` on `map_changed`.

## Test contract

`ui::restartFunnelForMap`: from each stage (k_playing, k_pick_spawn, k_pick_loadout, k_pick_role, k_watching), the result is k_pick_team, or k_watching when it was watching. team_count and roles are unchanged.

`ui::resetFunnelForMode(funnel, team_count, keep)`:
- keep true: team kept, role unset, loadout_confirmed false, has_body, watching and auto_pending false.
- keep false: team unset.
- Stage after: k_pick_loadout or k_pick_role with keep (roles decides), k_pick_team without.
- Precondition violation (keep with no team): undefined, not tested.

`forgetSpawnPicks`: every listed field cleared from a state where all were set; `pending_loadout`, `pending_loadout_index` and `loadout_picks` unchanged.

`restartFunnelForMapChange`: from k_playing, from the death zoom and from the spawn screen with a remembered spot, the result is the spawn screen with no spot, team step, and death fields cleared. Then a RespawnKey command produces no `SpawnRequest` (assert on `ShellRequests`).

`beginFunnelFrame` mode branch, with a view whose `mode_changes` advanced:
- ctf -> tdm with team 2: team kept;
- tdm -> ffa: team unset;
- a watching funnel: team unset and not watching;
- spot and death fields cleared in all three, and the spawn screen open.

Smoke (shell, through `stepShell` as the app drives it): a local-play shell spawned on map A with a remembered spot. The next frame has `map_changed` and a view of map B. Then press K and M: no `SpawnRequest` is issued and the spawn screen stays open at the team step. Then pick team, loadout and a spot on map B: exactly one `SpawnRequest`, at the picked spot.

Do not test: screen pixels, panel layout, timing constants.

## Playtest steps

- P-FUNNEL-20 Map change restarts the funnel (`./play` local play, then `./play --host` with a second client `./play --connect 127.0.0.1`). Spawn on `drop`, then `/force map rabbit_hole`. Correct: after the 3 s switch hold (`k_map_switch_hold_s`) the spawn screen opens at SELECT TEAM with no spawn marker on the map. K, M and Escape do not spawn you. After picking team, loadout and a spot you spawn there. Repeat while dead in the kill-cam and while held in the capsule. Wrong: a marker from the old map, or you spawn without picking. Over-corrected: you must pick the team again after a respawn on the same map (only a map change does that).
- P-FUNNEL-21 Mode change keeps the team (`./play --host` plus a second client, map `drop`, mode ctf, both on team 2). `/force mode tdm`. Correct: both land on the spawn screen with team 2 already picked, at the loadout step, no spawn marker. Then `/force mode ffa`: SELECT TEAM shows the teamless choice. Then `/force mode duel`: both are spectators until the ladder promotes them. Wrong: team 2 lost on ctf -> tdm, or a body spawns without a pick.

## Sequencing

1. `ui/join_flow.hpp`: `restartFunnelForMap` and the three-argument `resetFunnelForMode`, the `//unbound/game:mode_change` dep. The only caller (`shell/funnel.cpp`) is switched to `resetFunnelForMode(..., false)` in the same commit, so the tree builds with today's behaviour.
2. `forgetSpawnPicks` in `shell/death.hpp/.cpp`.
3. `shell/funnel.hpp/.cpp`: `restartFunnelForMapChange`, the new mode branch (predicate, forget, open screen), `followSessionMap` without `map_changed`; `shell/shell.cpp` wired. One commit, since `followSessionMap`'s signature and its caller change together.

After PLAN-mode-change-keeps-team. Disjoint from PLAN-flag-drop-on-respawn, PLAN-launch-clearance, PLAN-round-impact-on-path and the buckler plans.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (none new).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; no probe needed.
- [x] Playtest IDs free (P-FUNNEL-20, -21); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (ui -> game is allowed).
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
