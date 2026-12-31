# PLAN-spectator-spawn-marker: a spectator's spawn marker goes away

Status: ready
Pair: low
Backlog source: none; closes `docs/issues/low-26-12-31-02-spectators-spawn-marker-keeps-others-away.md`
Concept sources: none (no CSV row covers spawn reservations)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A player who becomes a spectator keeps its old spawn marker today, and in a mode without teams nobody can spawn near it. The host now removes the marker when a player becomes a spectator outside a ladder, so the spot is free at once.

## Scope

- In: joiners with and without an agent id, the listen host's own ego, `/spec`, a request refused for want of a player place, and spawn requests that a spectator sends.
- Out: players on a ladder (duel, slice wars) keep marker and remembered request; `last_spawn_request` and `m_local_last_spawn_request` are not touched for anybody; the reservation distance, `selectSpawn` and `spawnMarkerVisibleTo`; the client.

A ladder player's marker stays because it does no harm: a waiting player is on `k_spectator_team`, every ladder mode has numbered teams, and `spawnMarkerVisibleTo` and `selectSpawn` match equal sides only.

## Current state

All in `src/unbound/server/game_host.{hpp,cpp}`:

- `Joiner::spawn_marker` and `m_local_spawn_marker` are read by `reservationsExcept`, `spawnMarkers` and `spawnMarkersFor`, and cleared only by `resetTeamsForNewMode` and `changeMap`. `m_spawn_markers_dirty` makes the next `tick()` send the changed list.
- A player becomes a spectator through `applyTeamRequest` (`k_spectate`; a duelist's goes to `requestForfeit` instead), `forceSpectate`, `requestLocalSpectate` and `refusePlayerPlace`.
- A marker is written by `placeSpawnRequest` and `respawnLocal` also for a spectator, whose `resetAgent` then builds no body. The other writers (`spawnPromoted`, `respawnHeld`, `respawnForLive`) act on ladder entrants or players with a body or a team.
- `GameServer::isQueueEntrant(id)` is true exactly for an id on the ladder of a ladder mode. `Joiner::spectate_requested` is set by a spectate request and by `refusePlayerPlace`.
- `game_host_places_test.cc` `ASpawnRequestWithoutAFreePlaceLeavesTheSpawnMarkersAsTheyWere` pins, in its `reserved_before` case, that a refused joiner keeps an earlier marker. `ASpawnRequestWithoutATeamPickLeavesAnEarlierMarkerAsItWas` builds a joiner that reserves, then spectates, and expects its marker to stay. Both change with this plan.

## Design

Two private helpers, and one guard at each of the two writers:

- `spectatesOutsideLadder(agent_id)`: `m_server.teamOf(agent_id) == k_spectator_team && !m_server.isQueueEntrant(agent_id)`.
- `dropMarker(std::optional<SpawnMarkerData>& marker)`: resets it and sets `m_spawn_markers_dirty` when it was set; nothing otherwise.

Where the marker goes:

- `applyTeamRequest`, `k_spectate`: a joiner without an id always; one with an id after `assignSpectator`, when `spectatesOutsideLadder`. The forfeit branch changes nothing.
- `forceSpectate`: after `assignSpectator`, the joiner's or the ego's marker, when `spectatesOutsideLadder`.
- `requestLocalSpectate`: the same after `assignSpectator`.
- `refusePlayerPlace`: the joiner's marker always. It holds no player place there, so it is on no ladder.

Where none is written:

- `placeSpawnRequest`: the request is still remembered and the `PlacedRequest` still returned, but no marker is set and the list is not marked dirty for a joiner with an id that `spectatesOutsideLadder`, and for one without an id when `spectate_requested` and `request.reserve_only`. A non-reserve request of a joiner without an id asks for a body and keeps its marker as today.
- `respawnLocal`: the same for the ego; everything after the marker runs as today.

`spawnMarkersFor` counts entries by "has a marker", which stays correct because the marker itself is cleared, not filtered on reading.

No new file, target, dependency, config key, wire or map-format change.

### Public API sketch

No signature changes. New private members:

```cpp
/// \brief Whether `agent_id` is a spectator that waits on no ladder: its team is k_spectator_team
///   and GameServer::isQueueEntrant is false. Such a player holds no spawn marker.
[[nodiscard]] bool spectatesOutsideLadder(std::uint64_t agent_id) const;
/// \brief Clears `marker` and marks the marker list dirty; does nothing when it is unset.
void dropMarker(std::optional<SpawnMarkerData>& marker);
```

Doxygen that changes with the behaviour:

- `spawnMarkers()`: "A player that becomes a spectator outside the ladder of a ladder mode (its own request, `forceSpectate`, `requestLocalSpectate`, or a request refused a player place) loses its reservation at once, and a spawn request it sends while spectating records none. The reserve-only request of a joiner without an agent id whose last team request was to spectate records none either. A ladder entrant keeps its reservation while it waits."
- The same method's clause that a request refused a player place "leaves an earlier marker as it was", and the class text under "Player places" that says the same: the refusal removes the marker. The clause that a request refused for having no team pick leaves an earlier marker goes: a joiner without an id loses its pick only by spectating or by a mode change, and both clear the marker.
- `respawnLocal`: the last spawn request is remembered while the ego spectates; the reservation only on a ladder.
- The comment at `Joiner::spawn_marker` ("dropped only when the joiner disconnects"), and the text at `placeSpawnRequest`, `refusePlayerPlace` and `forceSpectate`.

### Blast radius

- `//src/unbound/server:game_host`: 121 dependents, 97 of them tests; the header is edited once, in the same step as the `.cpp`.
- Expected size: `game_host.{hpp,cpp}`, one issue file, two test files; under 40 coder turns.

### Derived data

None.

## Acceptance criteria

- After a spectate request, `/spec` or a refused player place outside a ladder mode, the player has no entry in `spawnMarkers()`, for a joiner with an id, a joiner without one and the ego.
- In a mode without teams another player's spawn at that spot is placed exactly there.
- A spawn request from such a spectator, reserve-only or not, adds no entry and is still remembered as the last one.
- In a ladder mode a waiting player keeps its entry, and its promotion still places it at its last request.
- A refused forfeit changes no marker.
- The next `tick()` after a removal sends the shorter list.
- The issue file and the `ISSUE 26-12-31-02` line are gone; the Doxygen reads as above.

## Test contract

Through the public `GameHost` API over the loopback link (`game_host_test` or `game_host_places_test`, whichever fixture fits):

- Mode without teams, joiner A with a body at a spot, joiner B: A sends `k_spectate`; A's entry is gone; B's request for the same spot is placed there, not moved. The same with `forceSpectate(A)`.
- The ego: `respawnLocal` at a spot, then `requestLocalSpectate`; entry gone, a joiner spawns there. With `forceSpectate(k_ego_agent_id)` on a listen host the same.
- Joiner without an id in a mode with teams: a team picked, the first spawn refused by a full suit cap (entry present), then `k_spectate`: entry gone, and a player of each team spawns at the spot unmoved.
- Joiner without an id in a mode without teams, last request spectate: a reserve-only spawn request adds no entry; a non-reserve one gives a body and an entry.
- A spectator with an id sends a reserve-only and a non-reserve spawn request: no entry, no body.
- Duel: the waiting third player's entry stays through a spectate request and `forceSpectate`; after its promotion its body stands at its last requested spot.
- `ASpawnRequestWithoutAFreePlaceLeavesTheSpawnMarkersAsTheyWere`: the `reserved_before` case now expects the refused joiner's entry gone and every other entry unchanged; rename it to match.
- `ASpawnRequestWithoutATeamPickLeavesAnEarlierMarkerAsItWas`: after the spectate request the list is empty, and the refused spawn request leaves it empty; rename it to match.
- The marker batches a peer gets after the removal decode to `spawnMarkersFor(peer)`.
- Smoke: the first case, driven by datagrams through `poll()` and `tick()`.
- Must not be tested: the reservation distance's value, how far a blocked request is moved.

## Playtest steps

None: every effect is asserted by the host tests.

## Sequencing

1. The helpers, the calls, the two guards and the Doxygen, in one commit.
2. Delete the issue file and its link.

Can run at the same time as `PLAN-rejoin-keeps-team.md` or `PLAN-missing-server-map.md` (disjoint files).

## Open questions

None.
