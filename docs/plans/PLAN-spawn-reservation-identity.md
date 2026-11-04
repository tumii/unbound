# PLAN-spawn-reservation-identity: a joiner's spawn pick is checked against every reservation but its own

Status: ready
Pair: normal
Backlog source: issue `high-26-10-18-00-funnel-local-agent-id-before-spawn.md` (this plan closes it). Developer, session 11-04h: "first the small fix".
Concept sources: none (spawn funnel correctness; the reservation rule itself is unchanged).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A connected client that has not spawned yet believes its own agent id is 0, which is the listen host's id. Its spawn-pick check skips every reservation with id 0 as "its own". The host also publishes every unspawned joiner's reservation with id 0. So the joiner's screen:
- accepts a pick next to the host's reservation or another unspawned joiner's;
- cannot tell its own earlier reservation from theirs;
- draws unspawned joiners' markers with the host's name and colours.

The server checks reservations itself and then silently places the spawn elsewhere.

This plan gives every reservation an identity the client can trust:
- unspawned joiners are published as `k_unspawned_agent_id`, not 0;
- each joiner is sent the reservation list without its own unspawned reservation;
- the client's pick check skips only a marker carrying its own real agent id;
- an unspawned joiner draws its own reservation from its remembered pick, as local play already does.

## Scope

- In:
  - `GameHost::spawnMarkers()` publishing unspawned joiners with `k_unspawned_agent_id`;
  - a new `GameHost::spawnMarkersFor(PeerId)`;
  - per-joiner `k_spawn_markers` sends, with the record feed keeping the full list;
  - `acceptSpawnPick` skipping by `SessionView::local.agent_id`;
  - removal of `FunnelState::local_agent_id`;
  - the own-marker draw for an unspawned joined client;
  - Doxygen;
  - closing the issue;
  - P-FUNNEL-15.
- Out:
  - the reservation distance and refusal rules;
  - the server's `selectSpawn` relocation;
  - the Welcome;
  - provisional agent ids for unspawned joiners.

## Current state

- **Host publishing.** `GameHost::spawnMarkers()` (`src/unbound/server/game_host.cpp:234-248`, contract `game_host.hpp:507-511`) lists the host ego's marker (id `k_ego_agent_id` = 0) and each joiner's marker with `joiner.agent_id.value_or(0)`. `tick()` broadcasts `encodeSpawnMarkers(spawnMarkers())` to every peer and the record feed, on change and every `k_roster_rebroadcast_ticks` (`:1386-1391`, `broadcastAndFeed`). The feed's convergent group (`game_host.hpp:546-550`) and the class Doxygen (`:61`) describe it as a broadcast.
- **Host's own view.** The listen host builds its view's markers from `host.spawnMarkers()` (`src/unbound/app/session.cpp:2346-2349`). A joined client decodes `k_spawn_markers` (`:2978-2985`), and replays and spools go through `applyViewMessage` (`app/session_feed.cpp:248-253`). All use `toSpawnMarkerTag` (`session_feed.cpp:232`).
- **Pick check.** `acceptSpawnPick` (`src/unbound/shell/funnel_state.cpp:36-50`, contract `funnel_state.hpp:144-151`) skips markers with `m.agent_id == state.local_agent_id`. `FunnelState::local_agent_id` (`funnel_state.hpp:78-82`, ISSUE link) defaults to 0 and is set only while the local player has a body (`shell/funnel.cpp:302`). `funnel.hpp:158` names it.
- **Real local id.** `LocalPlayerView::agent_id` (`src/unbound/shell/session_datums.hpp:186-189`) is the real local id: nullopt before the first spawn or while waiting out a map change, 0 for local play and the listen host.
- **Drawing.** `spawnMarkersOf` (`src/unbound/shell/frame_assembly.cpp:61-94`) draws every marker of the view: roster colour and name by id, else grey "player"; an exclusion ring on the picking team's side. It adds the local player's own `funnel.remembered_spawn` (config colours and name, no ring) only for `in.session->local_play`, while not playing.
- **Server placement.** The server places a spawn through `selectSpawn` against every other reservation (`reservationsExcept(agent_id)`, `game_host.cpp:196-198`), so the server side is already correct.
- **Sentinel.** `k_unspawned_agent_id` = `UINT64_MAX` (`src/unbound/net/messages.hpp:34`) means "connected but not spawned".
- **Size.** k_spawn_markers at 64 clients is about 2.1 KB per message (net-15 probe), sent on change and on the slow re-broadcast.

## Design

### Server (`server/game_host`)

- `spawnMarkers()` lists each joiner's marker under `joiner.agent_id.value_or(k_unspawned_agent_id)`. The host ego stays `k_ego_agent_id`.
- `spawnMarkersFor(PeerId peer)` = `spawnMarkers()` without the entry of the joiner at `peer` when that joiner has no agent id. A joiner with an agent id, or an unknown peer, gets `spawnMarkers()` unchanged.
- In `tick()`, the spawn-marker step becomes:
  - `feedRecord(encodeSpawnMarkers(spawnMarkers()))`;
  - then for every joiner `m_link->sendTo(joiner.peer, encodeSpawnMarkers(spawnMarkersFor(joiner.peer)))`.

  Same trigger (on change and every `k_roster_rebroadcast_ticks`).
- The convergent group queued when the feed is turned on keeps `spawnMarkers()`. The class Doxygen at `:61` says k_spawn_markers goes to each peer as `spawnMarkersFor(peer)`.

### Client (`shell`)

- `acceptSpawnPick` skips a marker only when `in.view->local.agent_id` has a value and equals the marker's `agent_id`; it skips nothing when it has none. An unspawned joiner's own reservation is not in its list, so nothing of its own blocks it. A spawned client's own marker carries its real id. The listen host's carries 0, matching its `local.agent_id` of 0.
- `FunnelState::local_agent_id`, its update at `funnel.cpp:302` and its mention at `funnel.hpp:158` go.
- `spawnMarkersOf` draws `funnel.remembered_spawn` as the local player's own marker while not playing, when `in.session->local_play` or `!in.view->local.agent_id` (an unspawned joined client, whose own reservation the host leaves out of its list). Config colours and name, no ring, as today. A spawned joined client and the listen host draw their own from the list, as today.

### Docs (`net/messages`)

`encodeSpawnMarkers`' Doxygen "the server's broadcast of the known reservation set" becomes "the known reservation set as the server sends it to one peer (`GameHost::spawnMarkersFor`)". Doxygen only.

### Effect

- A joiner's screen refuses a pick within the reservation distance of the host's reservation or any other player's, before and after its first spawn, matching what the server will enforce.
- Unspawned joiners' markers draw grey "player" instead of the host's name: `k_unspawned_agent_id` has no roster entry.
- A replay or spool shows every reservation, since the feed is the full list.

Known limit: until its first spawn, a joiner's own marker is drawn at its picked point. If the server relocated that pick (only when two picks race), the marker shows the pick, not the relocated point, until the spawn.

### Public API sketch

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief Every known reservation (host ego + joiners that ever sent a spawn request past the
///   team-pick check; a request refused for having no team pick records none), the
///   k_spawn_markers payload of the record feed. Each entry carries the holder's `agent_id`
///   (k_ego_agent_id for the host itself, k_unspawned_agent_id for a joiner without an agent id)
///   and current team alongside its marker -- never the marker alone.
std::vector<SpawnMarkerEntryData> spawnMarkers() const;

/// \brief The k_spawn_markers payload sent to the joiner at `peer`: spawnMarkers() without that
///   joiner's own entry when it has no agent id (it cannot recognise an entry under
///   k_unspawned_agent_id as its own); spawnMarkers() unchanged when it has one, or when no joiner
///   is at `peer`.
[[nodiscard]] std::vector<SpawnMarkerEntryData> spawnMarkersFor(PeerId peer) const;
```

`src/unbound/shell/funnel_state.hpp`, `acceptSpawnPick`:

```cpp
/// \brief The client's half of the spawn-refusal rule for `point` (render mm): sets
///   spawn_pick_refused to spawnPickRefusal against pickingTeam, the view's zone owners and every
///   spawn marker of the view except one whose agent_id equals `in.view->local.agent_id` (none is
///   skipped while that is empty), at sessionReservationDistanceMm; returns whether it is k_none.
/// \pre `in.view`, `in.config`, `in.session` and `context.map` are non-null.
```

`FunnelState::local_agent_id` is removed.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/server/game_host.hpp` | `//src/unbound/server:game_host` | 45 |
| `src/unbound/shell/funnel_state.hpp` | shell target | small |
| `src/unbound/shell/funnel.hpp` | shell target | Doxygen only |
| `src/unbound/net/messages.hpp` | `//src/unbound/net:messages` | 108 (Doxygen only) |

Size:
- files: 8 (`game_host.hpp/.cpp`, `funnel_state.hpp/.cpp`, `funnel.hpp/.cpp`, `frame_assembly.cpp`, `messages.hpp`) plus the issue file;
- modules: 3 (server, shell, and net for one Doxygen sentence);
- about 50 to 70 coder turns.

### Derived data

| Item | Effect |
|---|---|
| Wire layout | Unchanged; the id meaning changes (0 → `k_unspawned_agent_id` for unspawned joiners). Old and new builds misdraw each other's unspawned markers only. |
| Replay format | Unchanged: the entry layout is the same. |
| STATUS | Join funnel bullet. |
| PLAYTEST | P-FUNNEL-15. |
| Issue | 26-10-18-00 closes (file and the link at `funnel_state.hpp:80`). |

## Acceptance criteria

1. `spawnMarkers()` and `spawnMarkersFor` are as sketched.
2. `tick()` feeds `spawnMarkers()` and sends each joiner `spawnMarkersFor(joiner.peer)`; the class and feed Doxygen say so.
3. `acceptSpawnPick` skips by `in.view->local.agent_id` as sketched, and `FunnelState::local_agent_id` no longer exists (`grep -rn "local_agent_id" src/unbound/shell` finds no funnel use).
4. `spawnMarkersOf` draws the remembered spawn for local play and for a client without an agent id, as in Design.
5. The issue file and its link are deleted.
6. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**`GameHost`**, on `makeFlatMap()` with `LoopbackLink`: the host ego reserved; joiner A unspawned with a reservation; joiner B spawned with a reservation.
- `spawnMarkers()` holds 0 for the host, `k_unspawned_agent_id` for A and B's agent id for B.
- `spawnMarkersFor(A's peer)` lacks A's entry and equals `spawnMarkers()` otherwise.
- `spawnMarkersFor(B's peer) == spawnMarkers()`.
- `spawnMarkersFor` of an unknown peer equals `spawnMarkers()`.
- After a marker change and one `tick()`, A's client receives a k_spawn_markers that decodes to `spawnMarkersFor(A's peer)`, and the record feed (when on) holds one that decodes to `spawnMarkers()`.

**`acceptSpawnPick`**, with a view and a point 1 m from a marker on the picking team's side and the reservation distance above 1 m:
- `local.agent_id` empty, marker id 0 (the host): refused (the defect's case).
- `local.agent_id` empty, marker id `k_unspawned_agent_id`: refused.
- `local.agent_id` 5, marker id 5: accepted.
- `local.agent_id` 0 (listen host), marker id 0: accepted.
- `local.agent_id` 5, marker id 0: refused.

**`assembleFrame` spawn markers**, not playing, with `funnel.remembered_spawn` set:
- `local_play` false and `local.agent_id` empty: the overlays hold one extra marker at the remembered spawn with the config name and no exclusion ring.
- `local.agent_id` 0 (listen host): no extra marker.
- Local play: the extra marker, as today.

**Must not be tested:** colours beyond "config colours" against "roster colours".

## Playtest steps

- **P-FUNNEL-15 Spawn reservations before a joiner's first spawn.**
  - Setup: machine A runs `./play --host` on `drop` and picks a spawn (reserved). Machines B and C join and stay on the spawn screen without spawning.
  - On B, pick a spot right next to A's reservation, then one next to C's (after C picks).
  - Correct: B's picks next to A's or C's reservation are refused on screen, with the spawn veil; B's own marker shows where B picked, in B's colours. C's marker on B's screen is grey "player", not A's name. After B spawns, B's marker shows in B's roster colours.
  - Wrong: B's pick next to A's is accepted and B then spawns somewhere else; C's marker shows A's name.

## Sequencing

1. **Server:** `spawnMarkers` ids, `spawnMarkersFor`, per-joiner send, Doxygen (`game_host.hpp`, `messages.hpp`).
2. **Shell:** `acceptSpawnPick`, remove `local_agent_id`, `spawnMarkersOf`; the issue file and link.

Run `tools/run_tests.sh` after each step and commit; each step builds on its own. After step 1 alone, an unspawned joiner's own reservation is missing from its screen until step 2 draws it.

Disjoint from the queued netcode plans, except that `game_host.cpp` is also edited by net-18 and the profile plan in other functions; the orchestrator merges `main` into the later branch.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed declaration has `\brief`; the existing `\pre` kept.
- [x] Numbers: none beyond existing constants.
- [x] "Current state" cited from `game_host.cpp/.hpp`, `funnel_state.*`, `funnel.cpp`, `frame_assembly.cpp`, `session.cpp`, `session_feed.cpp` and `session_datums.hpp` read for this plan.
- [x] No geometry premise; the reservation rule is unchanged.
- [x] P-FUNNEL-15 is the next free FUNNEL step (P-FUNNEL-14 is the last); issue 26-10-18-00 exists.
- [x] No new dependency edge.
- [x] Blast radius filled in; 8 files, 3 modules, one of them Doxygen only.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
