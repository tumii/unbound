# PLAN-capture-zones-3-respawn: the host drops a spawn into a lost zone

Status: ready
Branch: feature/capture-zones
Pair: normal
Backlog source: none; the developer's request is quoted in `docs/plans/PLAN-RUNWAY-capture-zones.md`
Concept sources: `guidance/unbound - gameplay.csv` row "spawn-where-you-want, after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout" (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a host, a spawn zone taken by the enemy stops working at once: a player still in his spawn hold there loses the body without a death, a pick there is forgotten, and a request for it is refused. The player is told why in chat and picks a new spot. Local play and the client's own memory of the spot follow in `PLAN-capture-zones-3b-client.md`.

## Scope

In:
- One shared predicate `spawnSpotLost`.
- `GameHost`: refusal at a request (joiner and the host's ego), the per-tick drop of lost picks, markers and held bodies.
- `k_match_state` goes out at once when a zone changes owner.

Out:
- `session/` and `shell/` (piece 3b). Until then a client's spawn screen opens with the old spot still remembered; its own pick rule refuses it there, so nothing breaks.
- Bots: they never ask for a spawn, and a team's bot is never placed in a zone that does not serve it.
- A body past its hold: it stays where it stands.
- Zones of kind `k_capture`: slice wars keeps today's silent relocation.

## Current state

After `PLAN-capture-zones-2b-rules.md`, `GameServer::zoneOwners()` is current right after each `GameServer::tick`, and 0 for every flag zone on the go-live tick.

- `src/unbound/rules/spawn_select.cpp`: `placeInZone` silently moves a request outside the team's zones to the nearest serving zone's anchor; `spawnPickRefusal` is the client's check.
- `src/unbound/server/game_host.cpp`:
  - `applySpawnRequest` handles a joiner's request, `placeSpawnRequest` records it (`Joiner::last_spawn_request`) and sets `Joiner::spawn_marker`; `respawnLocal` does both for the ego (`m_local_last_spawn_request`, `m_local_spawn_marker`).
  - `tick` runs, after the server tick: promotions, `respawnForLive` (go-live), `respawnDead`, `respawnRoundEnd`. A death with no request on record is refused with `k_no_spot`.
  - `matchStateChangedSinceBroadcast` compares phase, countdown, overtime, shootout lines and team scores, not the zone owners; those wait for the cadence.
- `src/unbound/server/game_server.cpp`: the private `removeBody` takes a body out without a death; `tick` records each living body's pouch, so a later `resetAgent` restores it.
- The client answers a `k_respawn_refused` without a live body by opening the spawn screen (`shell/death.cpp` `updateDeath`); it never reads the reason (`session/client_session.cpp`).
- No issue file is closed.

## Design

- **No new wire reason.** A lost spot is `k_no_spot`; only that enumerator's comment changes. The chat line says why.
- **Forget, not just skip.** The host clears the recorded request when its spot is lost. A later recapture does not bring it back, and the next death is refused by today's `k_no_spot` path.
- **Order in the tick.** The new `dropLostSpawns()` runs right after the go-live respawn and before `respawnDead()`, in every mode but `k_shootout`. So on the go-live tick the players are first placed in their nearest zone (runway decision 9), then the picks in the now neutral zone are forgotten, and no held body is left in one.
- **Order at a request.** The check is the first thing `applySpawnRequest` does, before the live-body branch. The team is the agent's, or `pending_team.value_or(0)` without an id (the expression `placeSpawnRequest` uses); a joiner without a team pick is team 0, for which the spot is not lost, so it reaches today's answer.
- No dependency edge, config key, binding, wire or map format change.

### Public API sketch

`src/unbound/rules/spawn_select.hpp`:

```cpp
/// \brief The server line a player gets when its spawn spot is lost (spawnSpotLost).
inline constexpr std::string_view k_spawn_spot_lost_line =
    "that spawn zone is not your team's: pick a new spot";

/// \brief Whether world point (x, y) is a spawn spot in a flag zone that `team_id` may not use
///   right now: some spawn zone linked to a `k_flag` zone contains the point, and no spawn zone
///   that serves `team_id` (zoneTeamServes over effectiveSpawnZoneTeam) contains it.
/// \detail Containment is pointInPlanShape, as for spawnPickRefusal. False for
///   k_spectator_team, for a point in no flag zone, and on a map without one. MERC is served by
///   every open zone, so for it only a closed flag zone is lost. Where it is true, spawnPickRefusal
///   is k_outside_zone or k_outside_bounds for a team that some zone serves. Pure.
/// \pre `zone_owners.empty() || zone_owners.size() == map.zones.size()`.
[[nodiscard]] bool spawnSpotLost(GameMap const& map, std::uint8_t team_id,
                                 std::span<std::uint8_t const> zone_owners, double x_mm,
                                 double y_mm);
```

`src/unbound/server/game_server.hpp`:

```cpp
/// \brief Takes `agent_id`'s body out of the world while its spawn hold runs
///   (`vitals.spawn_hold_remaining_ns > 0`): no DeathEvent, no stat, no life. Row, name, team, uid
///   and ladder place stay, as for a team switch. Returns whether a body was removed: false
///   without a body and for one whose hold is over.
/// \detail The pouch the body had at the last tick is what the next resetAgent gives.
/// \pre Between ticks.
bool withdrawHeldBody(std::uint64_t agent_id);
```

`src/unbound/server/game_host.hpp`, a paragraph in the class comment after "Spawn refusal":

```
- Lost spot: a k_spawn_request whose point is spawnSpotLost for the joiner's team (its pending
  funnel team without an id) is not placed. The joiner's recorded request is cleared, its marker
  and body stay as they are, and it gets k_spawn_spot_lost_line as one private server line. A
  non-reserve_only one is also answered by one k_respawn_refused(k_no_spot) on the reliable stream
  after the line, and by the Welcome, as for a spawnRefusalFor refusal; it builds no body and
  mints no id. This check comes before every other rule for spawn requests.
  respawnLocal does the same for the ego: recorded request cleared, line, and, not reserve_only,
  localRespawnRefusals() grows by one.
```

`tick()`, between "Go-live respawn" and "Death respawn":

```
\detail Lost spawns: in every mode but k_shootout, after the go-live respawn and before the death
  respawn, for the ego (once respawnLocal ran) and every joiner, each judged with its team and the
  zone owners after the step:
  - a recorded request whose point is spawnSpotLost is cleared;
  - a spawn marker whose point is spawnSpotLost is cleared, and the markers are broadcast;
  - a body in its spawn hold whose position is spawnSpotLost is withdrawn
    (GameServer::withdrawHeldBody) and the player refused with k_no_spot: a joiner gets one
    k_respawn_refused on its reliable stream, the ego adds one to localRespawnRefusals().
  A player whose request was cleared or body withdrawn gets k_spawn_spot_lost_line once, before the
  refusal; a delayed joiner gets no line for a cleared request. A victim of this tick whose request
  was cleared is then refused by the death respawn with k_no_spot. Bots are never touched. Never
  fed to the record feed.
```

"Match state on change" gains `GameServer::zoneOwners()` in its list. The same one-line additions go to the comments of `respawnLocal`, `localRespawnRefusals` and `matchStateChangedSinceBroadcast`.

Private: `void dropLostSpawns();` and `std::vector<std::uint8_t> m_last_broadcast_zone_owners;`, written where the other `m_last_broadcast_*` are.

`src/unbound/net/messages.hpp`, comment only: `k_no_spot = 0,  ///< no spot to spawn at: a death with no spawn request on record, or a request or held spawn in a flag zone the team does not own`.

### Blast radius

Dependents, at 7910b5a03: `//src/unbound/net:messages` 323 (one comment), `//src/unbound/server:game_server` 189, `//src/unbound/rules:spawn_select` 168, `//src/unbound/server:game_host` 121.
Size: 7 files (`spawn_select`, `game_server`, `game_host` as header and source, `messages.hpp`), no `BUILD.bazel`; about 45 coder turns.
`main` has changed `messages.hpp` and `game_host.*` since the fork, so the branch's merge from `main` may conflict there.

### Derived data

None: no wire layout, version, kernel, map or table change. Both kernel hashes stay.

## Acceptance criteria

1. `GameHost` and piece 3b can call the same `spawnSpotLost`; `game_host.cpp` holds no zone test of its own.
2. In the tick an enemy captures a zone, a joiner's and the ego's held body in it is gone from `state()`, with no `DeathEvent` for it and its deaths count unchanged.
3. That player gets exactly one `k_spawn_spot_lost_line` and one refusal (`k_no_spot`, or one more in `localRespawnRefusals()`).
4. A body past its hold in the same zone stays; its player's recorded request is cleared, so its next death is refused with `k_no_spot` and builds no body.
5. On the go-live tick no player with a body is refused: one held in, or with a pick in, a zone that turns neutral has a body in a zone that serves its team. Two exceptions: one who dies in that very tick with such a pick is refused like any death without a pick; a held body that `respawnForLive` skips, because even its current suit is over the cap, is withdrawn from the now neutral zone and refused like any other.
6. A `k_match_state` with the new owners is sent in the tick of the capture.
7. On a map without a flag zone, and in `k_shootout`, every existing host test passes unedited. If a test counts the match states of a slice-wars map, the extra one on an owner change is right, and the tester adjusts it.

## Test contract

- `spawnSpotLost`, on a map with a zone for team 1, one for team 2 and a flag zone with its team-0 spawn zone:
  - point in the flag zone's area: owner 0 -> lost for 1 and 2, not for MERC; owner 1 -> lost for 2 only; empty owners behave as the authored 0;
  - k_spectator_team: never; point in the enemy's plain zone or in no zone: never;
  - a serving zone overlapping the flag zone's area: not lost in the overlap, lost beside it;
  - a `k_capture` zone owned by the other team, or closed: not lost. Flag zone closed: lost for MERC too;
  - just inside and just outside the area's edge (1 mm each);
  - relation: wherever it is true, `spawnPickRefusal` is not `k_none`.
- `withdrawHeldBody`: held body -> true, gone, no death in the next tick's events, row and team kept, and a `resetAgent` after it gives the arm items it had; hold over, no body, unknown id -> false and nothing changes.
- Request (joiner with an id, joiner on its first spawn, ego through `respawnLocal`), each with reserve_only false and true, spot lost and not lost: body, id, line count, refusal count, Welcome, and the next death's answer (refused after a lost request, also when an earlier request was fine).
- Tick: held body in the zone; body past its hold; pick in the zone with the body elsewhere; marker in and outside the zone; two players of whom only one is concerned; a victim dying in the tick of the capture (one `k_no_spot`, one line); a zone lost and taken back before the death (still refused).
- A player who changes team while its pick lies in the old team's zone: the pick is cleared at the next tick.
- Go-live with the zone captured in warmup: criterion 5; with a body still held and with one past its hold.
- Match state: one is sent in the tick of an owner change off the cadence, none for an unchanged owner.
- Smoke scenario, `GameHost` over a `LoopbackLink` on the loaded `//maps:ubdev_side_base` in ctf, spawn hold 20 s: a team-1 body carries the zone flag home (`stageFlagCarry(0, id)`, `placeAgent` at its stand); a team-1 joiner asks for a spot at the anchor of the side base's spawn zone and is held there; a team-2 body does the same capture. The joiner's body is gone, it has one line and one `k_no_spot`, its match state names team 2, and a new request in its home zone gives it a body.
- Do not test: the wording of the line (use the constant), the order among different players, private members.

## Playtest steps

None here; what a player sees of it comes with piece 3b. Supersedes none.

## Sequencing

Each step builds on its own and ends in a commit.

1. `spawnSpotLost` and the line in `spawn_select.hpp/.cpp`; the comment in `messages.hpp`.
2. `GameServer::withdrawHeldBody`.
3. `GameHost`: the match state on an owner change.
4. `GameHost`: the request check in `applySpawnRequest` and `respawnLocal`, then `dropLostSpawns`, with the class and `tick` comments.

Not beside another plan that edits `game_host.*` or `game_server.*`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the 20 s hold is a test value, as in `death_respawn_test.cc`), and every criterion was checked against the rules.
- [x] Every "Current state" claim is cited from code read for this plan (piece 2b from its plan, since it has not landed).
- [x] Geometric, manoeuvre or search premises: none; derived data is listed.
- [x] Playtest steps: none needed.
- [x] Playtest and issue IDs: none used; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the edit to `messages.hpp` is one comment in the first step.
- [x] Simulation invariants hold: nothing in `stepWorld` changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
