# PLAN-rejoin-keeps-team: a reconnected player is back on its old team

Status: ready
Pair: normal
Backlog source: none; closes `docs/issues/low-26-12-31-01-old-team-cannot-be-picked-after-a-reconnect.md`
Concept sources: none (no CSV row covers a reconnect)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Not in parallel with `PLAN-missing-server-map.md`: both edit `session/client_session.{hpp,cpp}`. Either order works.

## Goal

After a host restart, an address change or an outage longer than 5 s the host treats the client as a new joiner without a team, while the player's funnel still holds the old one. The client now repeats the last team choice by itself, so the player only picks a spot (or presses K) and plays on.

Developer decision (2026-12-31): the client repeats the pick; the funnel does not go back to the team step.

## Scope

- In: remembering the last team, role or spectate choice in the session thread; repeating it to a host that has no agent id for this client; the header text; tests on the real client thread.
- Out: a body without a spawn request (the player still asks for it); any host, wire or funnel change; repeating loadout, chat or ready state; the order in which a spawn request and a team request made during the outage are sent; a server whose connections are all taken, which still answers the new Hello with "the server is full".

## Current state

- `src/unbound/session/client_session.cpp`, `runClientThread`:
  - A `TeamRequest` is taken from `team_buffer` and sent once as `encodeTeamRequest(TeamRequestData)`. `watching_by_choice` is `spectate && !ui::isLocalDuelist(match)`. Without an agent id `session_team` becomes `k_spectator_team` for a spectate request and 0 otherwise.
  - Main loop, `case MessageType::k_welcome`: `held_epoch` is the stream epoch before `adoptWelcome`. The receive loop has already reset `reliable` to the new epoch, so a payload queued in this case goes out on the new stream.
  - `case k_team_assigned` sets `session_team`; `case k_match_state` counts mode changes against `mode_changes_baseline`.
- `src/unbound/server/game_host.cpp`: a joiner without an id and without `pending_team` gets `k_pick_team_first_line` in a mode with teams (`placeSpawnRequest`). `applyTeamRequest` ignores an unplayable team and is idempotent for the same one. A spawn request waits behind a held team request (`flushDeferredRequests`), so a team request sent first is applied first.
- The old connection does not block the place: a client declares the outage after 3 s, and the host releases a twin with the same non-zero uid that was silent for `k_stale_takeover_ticks` (1 s) when the new connection's `k_player_info` arrives. The Welcome case sends that message before the next reliable drain.
- `src/unbound/shell/funnel.cpp` `pickTeam`: the funnel's own team sends no request. That stays right once the client repeats the pick; only the `// ISSUE 26-12-31-01` line goes.
- `src/unbound/net/host_tag_session_test.cc`: `AClientFollowsAHostThatRestartsOnItsPort` and `AClientWhoseAddressChangesGetsItsHostBack` stop at new snapshots, in a mode without teams.

## Design

- New leaf `src/unbound/session/team_memory.{hpp,cpp}`, target `//src/unbound/session:team_memory`, public, deps `//src/unbound/net:messages`, `//unbound/game:game_mode`, `//unbound/game:mode_change`, `//unbound/game:player_role`. No new dependency edge (`session -> net` and `session -> game` exist).
- `runClientThread` holds one `TeamMemory`:
  - where the team request is sent: `noteTeamRequest(memory, data, forfeit)` with `forfeit = team_request->spectate && ui::isLocalDuelist(...)`, the same call that `watching_by_choice` uses;
  - in `k_team_assigned`: `noteTeamAssigned(memory, assigned.team_id)`, forced or not;
  - in `k_match_state`, inside the branch where `mode_changes` changes: `noteTeamModeChange(memory, state.mode, rulesFor(state.mode).life, state.team_count)`.
- Repeat, at the end of the main-loop Welcome case: when `joiner_link.stream_epoch != held_epoch`, `joiner_link.local_id == k_unspawned_agent_id` and `memory.held`, send `encodeTeamRequest(*memory.held)` through `reliable` and set `session_team` to `k_spectator_team` for a held spectate, else 0, as for a fresh pick without an id.
  - A Welcome with a real agent id repeats nothing: the host kept the player and its team.
  - A map-wait re-Hello that is answered without an id repeats too; the host then either knows the same pick already or has lost it.
  - A respawn Welcome keeps the epoch and repeats nothing.
- The new host may run another mode: it ignores a team it does not have, and the funnel follows the announced team count as today.
- The new host may have no free player place: it answers like any pick, with `k_players_full_line` and the move to spectators.
- No config key, binding, wire or map-format change; no version bump.

### Public API sketch

```cpp
// src/unbound/session/team_memory.hpp
/// \brief The team choice a joined client repeats to a host that no longer knows it.
struct TeamMemory {
    /// The request to send again; empty: nothing was chosen, or a mode change dropped it.
    std::optional<TeamRequestData> held;
};

/// \brief Notes a team request the client sends: `held` becomes `sent`.
/// \detail With `forfeit` (a duelist's spectate request, which the host answers as a forfeit and
///   which does not make the player a spectator by choice) nothing changes. Pure on `memory`.
void noteTeamRequest(TeamMemory& memory, TeamRequestData const& sent, bool forfeit);

/// \brief Notes the team a k_team_assigned names.
/// \detail `k_spectator_team`: `held` becomes a k_spectate request (team 0, role k_flex). Any other
///   team: `held` becomes a k_join_team request for it. Its role is the held one when `held` was a
///   k_auto_team request or a k_join_team request for the same team, else k_flex. Pure on `memory`.
void noteTeamAssigned(TeamMemory& memory, std::uint8_t team);

/// \brief Notes a mode change to a mode of kind `kind`, life `life` and `team_count` teams.
/// \detail A held k_join_team request whose team `teamKeptAcrossModeChange(kind, life, team_count,
///   team)` keeps stays with role k_flex; every other `held` is dropped, a held spectate or auto
///   request included. The same rule as GameHost::resetTeamsForNewMode and the join funnel. Pure
///   on `memory`.
void noteTeamModeChange(TeamMemory& memory, ModeKind kind, LifeKind life, std::uint8_t team_count);
```

`runClientThread`'s Doxygen gains, after "Join order in a mode with teams":

> Rejoin: the thread remembers its last team choice (TeamMemory, session/team_memory.hpp). An adopted main-loop k_welcome of another stream epoch that carries k_unspawned_agent_id (a restarted host, a changed address, an outage past the host's timeout) makes it send that choice again on the new stream, before any later spawn request. So the first RespawnRequest after the reconnect gets a body on the old team without a new TeamRequest. No body is asked for by itself, and a k_welcome with an agent id repeats nothing.

### Blast radius

- `//src/unbound/session:client_session`: 31 dependents, 22 of them tests. `team_memory` is new. `shell/funnel.cpp` changes one comment.
- Expected size: 2 new source files, 1 new test, 5 changed files (`client_session.{hpp,cpp}`, `session/BUILD.bazel`, `funnel.cpp`, `host_tag_session_test.cc`), under 60 coder turns.

### Derived data

None: no snapshot, wire, kernel or map data changes.

## Acceptance criteria

- `team_memory.hpp` holds the three functions as sketched; `runClientThread` calls each at the place named in Design.
- In a mode with teams, after a host restart on the same port and after an address change, one new `RespawnRequest` gives the client a body on the team it had, with no new `TeamRequest`.
- A client that chose to spectate is a spectator again after a host restart, without a new request.
- A Welcome with an agent id, and one of the held stream epoch, cause no `k_team_request`.
- `runClientThread`'s Doxygen carries the rejoin rule.
- The issue file and the `ISSUE 26-12-31-01` line in `funnel.cpp` are gone.

## Test contract

- `team_memory_test` (new):
  - `noteTeamRequest`: join, auto and spectate are each held as sent, the role included; a later one replaces an earlier one; `forfeit` keeps what was held, also when nothing was.
  - `noteTeamAssigned`: the spectator team; the answer to a held auto request keeps its role; the same team keeps the role; another team drops it; nothing held before; team 0 after an auto request.
  - `noteTeamModeChange`: a kept team (role back to `k_flex`), a team the new mode lacks, a ladder mode, held spectate, held auto, nothing held.
- `host_tag_session_test`, real client thread, host in a mode with two teams, team 2 picked before the first spawn:
  - host restart on its port: wait until the view shows no body, publish one new `RespawnRequest`, and the view's own body is on team 2;
  - address change: the same;
  - spectate before the restart: the new host lists the client as a spectator by choice (`GameHost::serverInfo` spectator count, with player and spectator places configured).
  - The fixture's `startHost` needs the mode rules set on every new host.
- Smoke: the host-restart case is the smoke scenario.
- Must not be tested: the number of Hellos, the time a repeat takes, `session_team` itself.

## Playtest steps

- P-NET-91 Rejoin on the old team: machine A runs `./play --serve` on `drop` with `game_mode = tdm`, `bots = 0`; machine B joins with `./play --connect <A's IP>` (127.0.0.1 from the same machine is enough), picks the second team, spawns. Stop the server with Ctrl-C and start it again within about 10 s. Correct: B's picture freezes, then B is back without its body; K or a click on the map gives a body in the second team's colours, with no team pick. Wrong: the chat line that a team must be picked first, a body on the other team, or no way to spawn. Over: B gets a body without asking for one. Repeat as a spectator: B still watches after the restart and is not put on the spawn screen's team step.

Supersedes no step.

## Sequencing

1. `team_memory.{hpp,cpp}` and its target.
2. The calls and the repeat in `client_session.cpp`, the dep, the Doxygen.
3. Delete the issue file and the link in `funnel.cpp`.

Each step builds. `PLAN-spectator-spawn-marker.md` can run at the same time (disjoint files).

## Open questions

None.
