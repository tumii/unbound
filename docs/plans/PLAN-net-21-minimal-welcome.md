# PLAN-net-21-minimal-welcome: the Welcome carries the player's own agent, not the whole world

Status: ready (runs after PLAN-net-20-loadouts-on-join has merged)
Pair: normal
Backlog source: the netcode review in `PLAN-runway.md`. Developer, session 11-04h: start on the Welcome without its world, the last fragmented snapshot-like message.
Concept sources: guidance/unbound - netcode.csv rows "doctrine / filter-based approach (server): … state-snapshots (not so often)" and "movement: no instantanious movement (warping) possible …". No deviation or under-playtest file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The host sends a Welcome on connect, on every spawn and respawn, on spawn refusals and on map change. Each carries the full world with every agent's loadout:
- about 9 to 14 KB at 64 clients, in up to 12 fragments;
- at 5 % loss it arrives whole only about half the time;
- the net-15 probe at 64 clients saw 162 Welcomes against 140 lossless, and 4.2 % of all bytes at 32 clients under loss.

Snapshot parts (net-15) already deliver the world in datagrams that each decode alone, and net-20 delivers every loadout reliably. This plan shrinks the Welcome to the snapshot head, the flags and the recipient's own agent: one datagram.

A client that rebuilds its `GameClient` within the same session (first spawn, respawn, refusal) keeps every other agent, deployable and rubber patch from its last snapshot. So nothing vanishes on a respawn. Only a connect, a reconnect or a map change starts from the Welcome alone, until the first snapshot fills in the rest one snapshot interval later.

## Scope

- In:
  - `encodeWelcome` writing the reduced world;
  - `mergeWelcomeWorld` (new, `net`);
  - the session and the stress client merging at same-session Welcomes.
- Out:
  - when Welcomes are sent;
  - the loadout path (net-20);
  - snapshot parts;
  - a `GameClient` that adopts a new local id without a rebuild.

## Current state

- `encodeWelcome(agent_id, world, map_generation)` (`src/unbound/net/messages.hpp:297-302`, `messages.cpp:45-58`) writes the type byte, `u64 agent_id`, `u32 map_generation`, then `serializeWorldState(world, k_full | k_loadouts)`. `decodeWelcomeWorld` deserializes it (`messages.cpp:131`).
- Host send sites (`game_host.cpp`), all `encodeWelcome(…, m_server.state(), m_map_generation)`:
  - map change, unreliable and reliable (`:610-616`);
  - Hello (`:746`);
  - team-first refusal (`:798`);
  - spawn refusal (`:828`);
  - spawn and respawn (`:859`).
- Session Welcome case (`app/session.cpp:2834-2950`):
  - staleness by world tick, except after an outage or a map change;
  - on reconnect or map change, resets the reliable stream, intake and caches;
  - rebuilds `client` from the decoded world every time (`:2894-2896`), then re-arms overrides;
  - the pre-loop handshake builds the first client the same way (`:2583-2600`).
- Stress client (`tests/stress/stress_client.cpp:380-420`): the same.
- After net-20, the receivers keep a loadout cache and re-apply it after every rebuild, for agents not in the Welcome's world.
- `GameClient::lastSnapshot()` is the newest authoritative world as passed in (plus net-14's uncovered agents). `state()` is the predicted world.
- Record sizes:
  - snapshot head: magic 4, version 1, sections 1, tick 8, `next_deployable_id` 8, `flag_return_ns` 8, slice 48 = 78 B;
  - six section counts: 24 B;
  - a flag record: 100 B (`putFlag`, `serialization.cpp:1155-1165`);
  - an owner-form agent record with loadout: at most about 450 B (two rope pivots, aim target, laser mark).

## Design

### Reduced Welcome (`net/messages`)

`encodeWelcome` writes `serializeWorldState(reduced, k_loadouts | k_per_viewer | k_expiry_ticks, nullptr, agent_id)`, where `reduced` is `world` with:
- `agents` = only the agent whose id is `agent_id` (none when absent, for example `k_unspawned_agent_id`), so it is written in owner form;
- no projectiles, explosions, deployables or rubber patches (section bits off; rubber patches emptied);
- head and flags as `world`'s.

Size: 13 header + 78 head + 24 counts + at most 450 agent + 100 per flag. That fits one datagram (1192 B) for up to 6 flags. The CTF maps have 2.

The host's call sites stay as they are.

### Merge (`net/welcome`, new)

`mergeWelcomeWorld(welcome, previous)` returns `welcome`, plus:
- every agent of `previous` whose id `welcome` has no agent for, appended in `previous`'s order;
- `previous`'s deployables and rubber patches.

Projectiles and explosions stay empty: remote rounds come from the reconstructor, own rounds restart. The tick, head fields and flags are `welcome`'s.

### Receivers

In the session's Welcome case, when the Welcome is neither a reconnect nor a map change and a client exists, the receiver builds the new client from:

```cpp
mergeWelcomeWorld(decodeWelcomeWorld(datagram),
                  client->lastSnapshot() ? *client->lastSnapshot() : client->state())
```

Otherwise it builds from the decoded Welcome world alone, as does the handshake. The loadout cache (net-20) is applied as before: for agents not in the decoded Welcome world, which now means every agent but the player's own. The stress client does the same.

Between a connect, reconnect or map change and the first applied snapshot (one snapshot interval plus the link delay), the client's world holds only its own agent and the flags. That is accepted: these are screen transitions.

### Public API sketch

`src/unbound/net/messages.hpp`:

```cpp
/// \brief The Welcome: the recipient's id, the map generation and a reduced world.
/// \detail Layout: the type byte, `u64 agent_id`, `u32 map_generation` (GameHost's count of map
///   changes), then `serializeWorldState(reduced, k_loadouts | k_per_viewer | k_expiry_ticks,
///   nullptr, agent_id)`, where `reduced` is `world` with only the agent whose id is `agent_id`
///   (none when `world` has no such agent), no projectiles, explosions, deployables or rubber
///   patches, and `world`'s head fields (tick, next_deployable_id, rules) and flags. So that
///   agent is in owner form with its loadout, and the Welcome is one datagram for any world with
///   at most 6 flags. Every other agent's loadout reaches the client as k_agent_loadouts.
std::vector<std::byte> encodeWelcome(std::uint64_t agent_id, WorldState const& world,
                                     std::uint32_t map_generation = 0);
/// \brief The reduced world of a Welcome (see encodeWelcome), decoded by deserializeWorldState.
WorldState decodeWelcomeWorld(std::vector<std::byte> const& datagram);
```

`src/unbound/net/welcome.hpp` (new; target `//src/unbound/net:welcome`, deps `//unbound/state:world`):

```cpp
/// \brief The world a client rebuilds from at a Welcome within the same session: `welcome`
///   (tick, head fields, flags and its agents), plus every agent of `previous` whose agent_id no
///   agent of `welcome` has (appended in `previous`'s order), and `previous`'s deployables and
///   rubber patches; no projectiles or explosions. Pure.
[[nodiscard]] WorldState mergeWelcomeWorld(WorldState welcome, WorldState const& previous);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/net/messages.hpp` | `//src/unbound/net:messages` | 108 (Doxygen) |
| `src/unbound/net/welcome.hpp` | `//src/unbound/net:welcome` (new) | new |

Size: 6 files (`messages.hpp/.cpp`, `welcome.hpp/.cpp`, `src/unbound/net/BUILD.bazel`, `session.cpp`) plus `stress_client.cpp`; 3 modules (net, app, tests/stress); about 50 to 70 coder turns.

### Derived data

| Item | Effect |
|---|---|
| Snapshot version, replay format | Unchanged. The Welcome's world bytes are an ordinary snapshot encoding, and Welcomes are not recorded (`replay/stream_memory.hpp:21`). |
| Wire | The Welcome's content changes; old and new builds disagree on remotes until the first snapshot. |
| STATUS | The join bullet: the Welcome carries only the own agent and flags. |
| PLAYTEST | P-NET-32 (after net-17's P-NET-30 and the short-rounds plan's P-NET-31; the orchestrator renumbers if the order changes). |

## Acceptance criteria

1. `encodeWelcome` and `decodeWelcomeWorld` match the sketch; `net/welcome` exists with `mergeWelcomeWorld`.
2. The session and the stress client merge at same-session Welcomes as specified, and build from the Welcome alone otherwise.
3. A commit message on the branch holds runs (a) `--clients 32 --loss 5` and (b) `--clients 64` of `bazel-bin/tests/stress/stress_harness --map bazel-bin/maps/drop.fpsmap --duration 15`, each with its "Received payload by type" welcome line. Every Welcome is under 1192 B (the KB divided by messages, ×1024), and a's welcome share is below net-15's 4.2 %.
4. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**`encodeWelcome` / `decodeWelcomeWorld`** (world: 64 agents, deployables, projectiles, 2 flags, rubber patches)
- The decoded world holds exactly the recipient agent: equal to the host's agent field for field, loadout included. It holds the flags equal to the host's, the head fields, and no projectiles, explosions, deployables or rubber patches.
- With `k_unspawned_agent_id`, there are no agents.
- The datagram is at most `k_max_whole_payload_bytes` for that world.
- With 7 flags it may exceed; do not test above 6.

**`mergeWelcomeWorld`**
- A welcome with agent 5 and `previous` with agents 3, 5 and 9: the result has 5 (the welcome's), then 3 and 9 in `previous`'s order, `previous`'s deployables and rubber patches, the welcome's flags and tick, and no projectiles.
- An empty `previous` gives the welcome.

**Stress client**
- An existing client with three remote agents receives a respawn Welcome (same generation). After the rebuild, `state()` still holds the three remotes, before any new snapshot.
- After a map-change Welcome it holds only its own agent until the first snapshot.

**Must not be tested:** exact Welcome sizes beyond the one-datagram bound.

## Playtest steps

- **P-NET-32 Minimal Welcome.**
  - Setup: machine A runs `./play --host` on `drop` with `bots = 8`; machine B joins over Wi-Fi far from the access point (some loss).
  - On B: join, spawn, die and respawn five times; change the map once (`/force map`).
  - Correct: B's join and every respawn are prompt; on respawn the other players and the deployables stay on screen, with no blink. After the map change the world fills in within a moment. Remote players show their correct weapons.
  - Wrong: remotes blink out on respawn; B stalls on respawn; remotes hold wrong or empty weapons (loadouts missing).

## Sequencing

1. **`net`:** reduced `encodeWelcome`, Doxygen, the `welcome` target and `mergeWelcomeWorld`. Run `bazel test //src/unbound/net/...`. Some existing tests that read remote agents from a Welcome need retargeting to the reduced world; the coder lists them.
2. **Session and stress client** merge. Run `tools/run_tests.sh`, commit.
3. **Probe:** runs a and b in an empty commit "stress: minimal welcome probe".

Steps 1 and 2 form one behaviour change: after step 1 alone, a respawn shows remotes only from the next snapshot. Do not merge between them.

After net-20. Disjoint from net-16, net-17 and net-19. It touches `session.cpp` in the Welcome case also edited by net-18 (another line) and the spawn-reservation plan (another function).

## Open questions

None.

## Ready checklist (planner)

- [x] Every declaration in the API sketch has `\brief`; no preconditions.
- [x] Numbers: record sizes recomputed from `serialization.cpp`; datagram bound from `fragment.hpp`; Welcome share from the net-15 probe.
- [x] "Current state" cited from `messages.*`, `game_host.cpp`, `session.cpp`, `stress_client.cpp` read for this plan.
- [x] No geometry premise. The "up to 6 flags" bound is derived from record sizes and tested at 2 flags plus the size assertion.
- [x] P-NET-32 next after the queued NET steps; no issue IDs.
- [x] New edge `net:welcome -> state:world` (`net -> state` allowed via the existing net targets).
- [x] Blast radius filled in; 3 modules, at the limit.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
