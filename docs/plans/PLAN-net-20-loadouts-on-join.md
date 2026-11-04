# PLAN-net-20-loadouts-on-join: every agent's loadout reaches a joiner without the Welcome's world

Status: ready
Pair: normal
Backlog source: the netcode review in `PLAN-runway.md`. Developer, session 11-04h: start on the Welcome without its world. This plan is the first of two: it moves the one thing only the Welcome's world delivers, every agent's loadout, onto the reliable stream. `PLAN-net-21-minimal-welcome` then shrinks the Welcome.
Concept sources: guidance/unbound - netcode.csv row "doctrine / filter-based approach (server): … state-snapshots (not so often)". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Loadouts never ride snapshots. A joiner learns every agent's loadout from the Welcome's world (serialized with `k_loadouts`), and later changes from `k_agent_loadouts` on the reliable stream. To shrink the Welcome to the player's own agent (net-21), the full set must come from somewhere else first.

This plan does two things:
- the host queues every agent's loadout on a joiner's reliable stream whenever its view of the world starts over (Hello, map change);
- the session and the stress client keep the loadouts they learn in a cache and put them back into every `GameClient` they rebuild.

No behaviour changes while the Welcome still carries every loadout; it is the safe first half.

## Scope

- In:
  - `GameHost` queueing the full loadout set after a Hello and after a map change;
  - a session-side loadout cache, filled by `k_agent_loadouts` and by each Welcome's agents, applied after every `GameClient` construction;
  - the same in the stress client.
- Out: the Welcome's content (net-21); the loadout message format.

## Current state

- `GameHost::tick` sends `m_server.loadoutChanges()` to every joiner reliably, at most 255 rows per `k_agent_loadouts` (`game_host.cpp:1239-1248`).
- `onHello` (`game_host.cpp:711-760`) resets the joiner's acks, sent list, pending events and reliable stream, then sends `k_session_info`, the Welcome (`encodeWelcome(agent_id or k_unspawned_agent_id, state, generation)`), match state and sim rules.
- `changeMap` (`:573-620`) sends each joiner `k_session_info` and the Welcome, both unreliably and on its reliable stream (`:608-616`).
- `encodeAgentLoadouts(std::vector<AgentLoadoutEntryData>)` (`messages.hpp:685`) takes rows `{agent_id, loadout}`; the server state's agents carry `spawn.loadout`.
- `GameClient` (`client/game_client.hpp:50-68`): its constructor remembers the loadout of every agent in `initial`; `setAgentLoadout(id, loadout)` remembers one and writes it now; `applySnapshot` writes the remembered ones into each snapshot.
- Session (`app/session.cpp`):
  - builds the client in the pre-loop handshake (`:2583-2600`) and in the Welcome case (`:2894-2896`), each time from `decodeWelcomeWorld`;
  - forwards `k_agent_loadouts` rows only to the current client (`:3146-3151`); the listen host's local path at `:1865`.
- Stress client (`tests/stress/stress_client.cpp:416-420, 504-506`): the same pattern.

## Design

### Host

`queueAllLoadouts(Joiner&)` (private) sends `encodeAgentLoadouts` of `{agent_id, spawn.loadout}` for every agent of `m_server.state().agents`, in state order, at most 255 rows per message, on `joiner.reliable`. It is called:
- in `onHello`, after the reliable stream reset and before the Welcome;
- in `changeMap`, for every joiner, after its reliable Welcome.

An empty world sends nothing.

### Session (`app/session.cpp`) and stress client

The receiver holds `std::unordered_map<std::uint64_t, AgentLoadout> agent_loadouts`:
- every `k_agent_loadouts` row sets its entry, and is still forwarded to the current client;
- every Welcome sets the entries of the agents in its decoded world, which carry their loadouts;
- after every `client.emplace` (handshake and Welcome case), the receiver calls `client->setAgentLoadout(id, loadout)` for every cached entry whose id is not an agent of that Welcome's decoded world. Those agents' loadouts came with the Welcome and are newer;
- the cache is cleared on a reconnect and on a map change, before the new Welcome's entries go in.

The stress client does the same with its `m_client`.

### Public API sketch

No public declarations change. `GameHost`'s class Doxygen (the reliable stream's contents, `game_host.hpp` near `:61`) gains: "after a Hello and after a map change, every agent's loadout as k_agent_loadouts (at most 255 rows each), before the Welcome on a Hello and after it on a map change".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/server/game_host.hpp` | `//src/unbound/server:game_host` | 45 (private declaration plus Doxygen) |

Size: 4 files (`game_host.hpp/.cpp`, `session.cpp`, `stress_client.cpp`, plus `stress_client.hpp` for the member); 3 modules (server, app, tests/stress); about 40 to 60 coder turns.

Three modules is at the limit: the host and both receivers change together, each edit small.

### Derived data

None. The wire format is unchanged; only extra reliable messages are sent on join and map change. STATUS's netcode bullet: loadouts reach a joiner through `k_agent_loadouts` on join.

## Acceptance criteria

1. `GameHost` queues the full loadout set as specified after a Hello and after a map change, with the class Doxygen saying so.
2. The session and the stress client keep and re-apply the loadout cache as specified.
3. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**`GameHost`**
- A host with the ego and two bots of distinct loadouts. A client Hellos over `LoopbackLink`, and its reliable stream delivers (before the Welcome) `k_agent_loadouts` rows equal to every agent's `{agent_id, spawn.loadout}`.
- After `changeMap`, the same arrives after the reliable Welcome.
- With 300 agents (a test world), the rows split into messages of at most 255.

**Stress client (stands in for the session's identical rule)**
- Setup: an existing client receives `k_agent_loadouts` for agent 7, then a Welcome whose world lacks agent 7 (constructed by the test with `encodeWelcome`).
- The rebuilt client's agent 7 carries the cached loadout in its next applied snapshot.
- A Welcome whose world holds agent 7 with another loadout keeps the Welcome's.

**Must not be tested:** message counts beyond the 255 split.

## Playtest steps

None: no visible change. Net-21's step covers loadouts on remotes.

## Sequencing

1. Host `queueAllLoadouts` and its two calls; Doxygen. Commit.
2. Session cache; stress client cache. Run `tools/run_tests.sh`, commit.

Disjoint from net-16 and net-17. It touches `game_host.cpp` and `session.cpp` in other functions than net-18 and the spawn-reservation plan; the orchestrator merges `main` into the later branch.

## Open questions

None.

## Ready checklist (planner)

- [x] No public API change; Doxygen addition sketched.
- [x] No numbers beyond the existing 255-row cap.
- [x] "Current state" cited from `game_host.cpp`, `messages.hpp`, `game_client.hpp`, `session.cpp`, `stress_client.cpp` read for this plan.
- [x] No geometry premise.
- [x] No playtest or issue IDs.
- [x] No new dependency edge.
- [x] Blast radius filled in; at the module limit with the reason stated.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
