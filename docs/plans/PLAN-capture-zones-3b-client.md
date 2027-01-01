# PLAN-capture-zones-3b-client: local play and the client forget a lost spot

Status: ready
Branch: feature/capture-zones
Pair: normal
Backlog source: none; the developer's request is quoted in `docs/plans/PLAN-RUNWAY-capture-zones.md`
Concept sources: `guidance/unbound - gameplay.csv` row "spawn-where-you-want, after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout" (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When a team loses a zone, its players' spawn screens open without the lost spot, in every kind of session. Local play, which has its own copy of the host's respawn path, drops a lost spawn by the same rule as the host.

## Scope

In:
- The shell forgets the remembered spot when its zone is lost.
- Local play: refusal at a request, the lost pick forgotten, the held ego withdrawn, the go-live case.
- The shell reads zone owners only when they fit the loaded map.

Out:
- The host (piece 3). Colours, markers and texts beyond the chat line (piece 4).
- Showing on the spawn screen why it opened: the chat line says it.
- The tutorial: it keeps its own respawn.

## Current state

After `PLAN-capture-zones-3-respawn.md`: `spawnSpotLost` and `k_spawn_spot_lost_line` (`src/unbound/rules/spawn_select.hpp`), `GameServer::withdrawHeldBody`.

- `src/unbound/shell/funnel_state.hpp`: `FunnelState::remembered_spawn` is the last published spot, `reopen_with_spot` whether the screen was opened with one. `forgetSpotOnTeamChange` (`funnel.cpp`) resets both. `acceptSpawnPick` already refuses a pick outside the team's zones from `view.match.zone_owners`.
- `src/unbound/shell/shell.cpp`: each frame calls `syncFunnelFromView`, later `updateDeath`, which opens the spawn screen on a refusal and reads `remembered_spawn` for `reopen_with_spot`.
- `SessionView::match.zone_owners` is empty before the first match state and for a delayed watcher (`redactedMatchState`).
- After a map change a client keeps the old map's owners until the next match state. `effectiveSpawnZoneTeam` indexes them without a size check, and both shell readers pass them on as they are: `acceptSpawnPick` (`funnel_state.cpp`) and the zone overlay (`frame_assembly.cpp`), which draws on the spawn screen a map change opens. Fewer old owners than new zones is a read past the end.
- `src/unbound/session/local_session.cpp`: `last_respawn` is the last served request; `serve_ego_respawn` serves one and counts a refusal; `answer_ego_death` and `answer_ego_round_end` follow each of the two `server.tick` calls. A death without `last_respawn` counts a refusal. Local play has no go-live respawn: bodies stay where they are.
- `src/unbound/session/local_respawn.hpp` holds the tested part of that path (`respawnLocalEgo`).
- No issue file is closed.

## Design

- **Shell.** `forgetLostSpot` runs right after `syncFunnelFromView`, so the spawn screen that `updateDeath` opens in that frame has no spot. Commands earlier in the frame are covered by `acceptSpawnPick`.
- **Owners that fit.** `zoneOwnersForMap` is the shell's only way to the view's zone owners: `acceptSpawnPick`, the overlay in `frame_assembly.cpp` and `forgetLostSpot` all use it. Owners of another length count as none, so the overlay and the pick rule fall back to the authored owners until the new match state arrives.
- **Local play.** A pure function in `local_respawn` says what is lost; the session thread acts on it in a lambda `answer_lost_spawn(phase_before)`, called after both `server.tick` calls, before `answer_ego_death`. It does nothing in a tutorial. `phase_before` is `server.match().phase` before the tick.
  - `k_none`: nothing.
  - `k_request`: `last_respawn` is reset, the line is posted.
  - `k_held_body` on a tick that went from `k_warmup` to `k_live`, with `last_respawn` set: the request is served again through `serve_ego_respawn`, with the body's own `hold_until_release`; `respawnLocalEgo` places it in the nearest zone that serves the team (runway decision 9). Then `last_respawn` is reset and the line posted. No refusal is counted.
  - `k_held_body` otherwise: `server.withdrawHeldBody(k_ego_agent_id)`, `last_respawn` reset, the line posted, one refusal counted.
- **Request in local play.** Where a taken `RespawnRequest` is served (not tutorial, not spectator, not reserve_only): when its point is `spawnSpotLost`, `last_respawn` is reset, the line posted and one refusal counted, and it is not served; `last_spawn_state` is not written.
- **Accepted:** with the spot forgotten, a loadout pick during a hold or in play publishes nothing (as today without a remembered spot); it counts from the next spot picked. This shows only after going live out of a captured zone, and for a living player whose zone was lost.
- Dependency edges: `//src/unbound/shell:funnel` and `//src/unbound/session:local_session` gain `//src/unbound/rules:spawn_select`. Both modules already use it (`shell:funnel_state`, `session:local_respawn`).

### Public API sketch

`src/unbound/shell/funnel_state.hpp`:

```cpp
/// \brief The view's live zone owners for `map`: view.match.zone_owners when it has exactly
///   map.zones.size() entries, else empty (the authored owners for every reader).
/// \detail Empty before the first match state, for a state without owners, and after a map change
///   until the new map's match state when the two maps' zone counts differ. The span points into
///   `view`.
[[nodiscard]] std::span<std::uint8_t const> zoneOwnersForMap(SessionView const& view,
                                                             GameMap const& map);
```

`src/unbound/shell/funnel.hpp`:

```cpp
/// \brief Forgets a remembered spot whose zone the picking team lost: when
///   spawnSpotLost(map, pickingTeam(state), zoneOwnersForMap(view, map), the spot's x, y),
///   remembered_spawn and reopen_with_spot reset.
/// \detail Nothing else changes: no request is issued, the screen stays. Nothing happens without a
///   remembered spot, and while zoneOwnersForMap(view, map) is empty.
///   Frame order (shell::stepShell): right after syncFunnelFromView, before updateDeath.
void forgetLostSpot(FunnelState& state, SessionView const& view, GameMap const& map);
```

`src/unbound/session/local_respawn.hpp`:

```cpp
/// \brief What the current zone owners took from local play's ego.
enum class LocalSpawnLoss : std::uint8_t {
    k_none,       ///< nothing
    k_request,    ///< only the remembered request's spot
    k_held_body,  ///< the body in its spawn hold (whether or not the request's spot is lost too)
};

/// \brief Judges the ego's body and `last_respawn` with spawnSpotLost under server.map(),
///   server.teamOf(k_ego_agent_id) and server.zoneOwners().
/// \detail k_held_body when the ego has a body with `vitals.spawn_hold_remaining_ns > 0` whose
///   position is lost; else k_request when `last_respawn` is set and the position of its
///   initial_state is lost; else k_none. Changes nothing.
/// \pre Between ticks.
[[nodiscard]] LocalSpawnLoss localSpawnLoss(GameServer const& server,
                                            std::optional<RespawnRequest> const& last_respawn);
```

`src/unbound/session/local_session.hpp`, in the "Death respawn" part: the remembered request is kept "until its spot is lost (spawnSpotLost)"; then the four cases and the request rule of the Design section, and the lost spot added to the list of refusals that count in `respawn_refusals`.

### Blast radius

Dependents, at 7910b5a03: `//src/unbound/shell:funnel_state` 27, `//src/unbound/shell:funnel` 24, `//src/unbound/session:local_respawn` 18, `//src/unbound/session:local_session` 16; `//src/unbound/shell:frame_assembly` 22 at da18a4373. No shared header changes.
Size: 12 files (`funnel_state.hpp/.cpp`, `funnel.hpp/.cpp`, `frame_assembly.cpp`, `shell.cpp`, `local_respawn.hpp/.cpp`, `local_session.hpp/.cpp`, two `BUILD.bazel`), two modules, about 45 coder turns.
`main` has changed `shell.cpp`, `frame_assembly.cpp`, `local_session.cpp` and both `BUILD.bazel` since the fork, so the branch's merge from `main` may conflict there.

### Derived data

None.

## Acceptance criteria

1. `funnel.cpp` and `local_respawn.cpp` decide through `spawnSpotLost`; neither has a zone test of its own.
2. After the owners change against the player's team, `FunnelState::remembered_spawn` is unset in the first frame whose view carries them, also while the player lives.
3. In local play an ego held in a zone its team loses has no body after that tick, no death is counted, and `respawn_refusals` grows by one.
4. In local play a tick that goes live leaves an ego held in a captured side base held in its team's zone, with no refusal counted.
5. In local play a request for a lost spot gives no body, one line and one more refusal.
6. On a map without a flag zone every existing shell and session test passes unedited.
7. In `src/unbound/shell`, only `zoneOwnersForMap` reads `SessionView::match.zone_owners` (tests aside).

## Test contract

- `zoneOwnersForMap`: as many owners as zones, one fewer, one more, none; a map without zones.
- `acceptSpawnPick` and the overlay's `spawn_zone_effective_teams`, on a map with a linked spawn zone: with owners of another length both answer as with empty owners.
- `forgetLostSpot`: spot in the flag zone with owner own team / neutral / enemy; spot in the home zone; no spot; owners empty; owners of another length; the funnel's pick of a team against `server_team` (what `pickingTeam` gives). Assert both fields, and that `app_mode`, `map_edit_mode` and the requests are untouched.
- Shell, one frame through `stepShell`: a view in play without a body, with one more respawn refusal and owners that lose the spot: the spawn screen is up, without a remembered spot and with `reopen_with_spot` false.
- `localSpawnLoss`: body held / past its hold / none, each in a lost and in a served zone, with `last_respawn` unset, lost and served; the held body wins over the request; a spectator gives `k_none`.
- Smoke scenario, `runPhysicsThread` on the loaded `//maps:ubdev_side_base` in ctf: as team 1, request a spot at the anchor of the neutral side base's spawn zone. No body appears, `respawn_refusals` is 1 and the chat ring holds `k_spawn_spot_lost_line`; a request in the home zone then gives a body.
- Criteria 3 and 4 need an owner change, which the session thread offers no hook for. Test them as far as `localSpawnLoss`, `withdrawHeldBody` and `respawnLocalEgo` on a `GameServer` reach (owners through `setZoneOwners` or a staged flag carry); the reviewer checks the lambda against the four cases.
- Do not test: the wording of the line, the frame count until a screen opens.

## Playtest steps

- P-FUNNEL-45 Losing a side base over a link. `./play --host` with mode ctf, `bots 0`, `respawn_delay_s = 8`, kill cam off, then `/dev_test_map ubdev_side_base`; a second client `./play --connect 127.0.0.1`. Host on CORE, client on DEEP, both in the light suit. The host carries the side base's flag to its own flag at home, then presses K and picks a spot in the side base; while the host waits there for SPAWN NOW, the client carries the side base's flag to its own flag.
  Correct: the host's waiting view ends at once, the spawn screen opens with the side base no longer marked as the host's and no spot of its own on the map; the chat says "that spawn zone is not your team's: pick a new spot"; a pick at home spawns as usual. Repeat with the host alive outside the side base when it falls: nothing interrupts play, the chat line appears, and the next death lands on the spawn screen.
  Wrong: a kill or death is announced, the camera jumps or stays black, the host is put at another base without asking, or the screen closes by itself. Over-corrected: a host standing in the side base with its spawn over is thrown out of play.

Supersedes none.

## Sequencing

Each step builds on its own and ends in a commit.

1. `zoneOwnersForMap`, and its use in `acceptSpawnPick` and `frame_assembly.cpp`.
2. `forgetLostSpot` with its dep, and the call in `shell.cpp`.
3. `LocalSpawnLoss` and `localSpawnLoss`.
4. `local_session`: the request rule and `answer_lost_spawn`, the dep and the header comment.

Not beside another plan that edits `shell.cpp` or `local_session.cpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the 8 s delay is a playtest setting, as in P-FUNNEL-41), and every criterion was checked against the rules.
- [x] Every "Current state" claim is cited from code read for this plan (piece 3 from its plan, since it has not landed).
- [x] Geometric, manoeuvre or search premises: none; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms; none is superseded.
- [x] P-FUNNEL-45 is free on this branch (the last one is P-FUNNEL-44); no "with tests" in coder steps.
- [x] No new module edge; no include cycle.
- [x] Blast radius filled in; no shared header changes; two modules, 12 files.
- [x] Simulation invariants hold: nothing in `stepWorld` changes.
- [x] Acceptance criteria and test contract cover every "In" scope line; what only the reviewer can check is named.
- [x] Open questions empty.
