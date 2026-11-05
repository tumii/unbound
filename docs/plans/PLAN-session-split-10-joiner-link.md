# PLAN-session-split-10-joiner-link: one tested Welcome and map-generation rule for the joining client and the stress client

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main"; issue `docs/issues/low-26-09-26-11-*.md` ("The client-side generation drop rule and duplicate-Welcome idempotence live in `runClientThread` and private `StressClient` members with no public seam ... Add a seam and tests."). Series: PLAN-session-split-0-package.md "Series".
Concept sources: none (netcode structure; no wire change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Decisions (developer, 2026-11-05)

- **Scope.** Plan 10 does not turn the client's whole message switch into a function, because the switch touches about 30 pieces of thread state. It extracts the pure core issue 26-09-26-11 names: which Welcome replaces the held world, what kind of replacement it is, and which `k_game_events` batches belong to the held world.
- **Shared with the stress client.** The stress client adopts Welcomes through the same functions. Its Welcome rule changes to the real client's, and stress harness numbers may shift (see Design).
- This is the series' last plan. `PLAN-session-split-0-package.md` is deleted when it lands.

## Goal

A joining client must not let a duplicated or reordered UDP Welcome reset its prediction to an older world. A declared outage, an announced map change and a new map generation must each let the next Welcome replace the world, and game events of another map's world must be dropped.

`runClientThread` writes these rules inline over six thread locals. The stress client writes a looser version over its own members: it drops only an exact duplicate, and never checks unspawned Welcomes. Neither is testable. This plan puts the rules in one leaf, `session/joiner_link`, with unit tests. Both clients call it, so the stress harness exercises the real client's rule.

## Scope

- In:
  - New `src/unbound/session/joiner_link.{hpp,cpp}` (`:joiner_link`): `JoinerLink`, `WelcomeFacts`, `WelcomeAdoption`, `adoptWelcome`, `acceptsGameEvents`.
  - `src/unbound/session/client_session.cpp`:
    - the six locals `local_id`, `event_generation`, `last_welcome_ns`, `connection_lost`, `awaiting_map_welcome`, `map_wait_hello_sent` become the fields of one `JoinerLink link;`;
    - the `k_welcome` case decides through `adoptWelcome`; the `k_game_events` case through `acceptsGameEvents`.
  - `tests/stress/stress_client.{hpp,cpp}`: `m_agent_id`, `m_event_generation` and `m_last_welcome_tick_ns` become `JoinerLink m_link;`. The `k_welcome` case adopts through `adoptWelcome`; `k_game_events` filters through `acceptsGameEvents`.
  - The two `ISSUE 26-09-26-11` link lines are deleted (coder); the issue file is deleted on landing (orchestrator).
- Out:
  - The rest of the switch;
  - the reliable-restart skip in the receive loop (it reads `link.connection_lost` and `link.map_wait_hello_sent` but stays inline);
  - the handshake loop's own first-Welcome handling (unchanged; it now writes the link's fields);
  - the stress client's outage handling (it has none);
  - issue 26-11-04-15 (loadout cache);
  - any wire change.

## Current state

At `main` 0f6e596 (session-split 0 to 9 and 7b merged; 9b may run in parallel).

- **`src/unbound/session/client_session.cpp`** (1263 lines), in `runClientThread`:
  - declarations: l.188 `std::uint32_t event_generation = 0;`, l.189 `std::uint64_t local_id = k_unspawned_agent_id;`, l.208 `bool awaiting_map_welcome = false;`, l.213 `bool map_wait_hello_sent = false;`, l.403 `std::int64_t last_welcome_ns = toNanos(client->state().tick);` (after the handshake), l.532 `bool connection_lost = false;`. The comments above them stay above the new struct's fields' uses.
  - Uses: `local_id` 28, `event_generation` 6, `last_welcome_ns` 3, `awaiting_map_welcome` 6, `map_wait_hello_sent` 4, `connection_lost` 9 (grep counts, declarations included).
  - Handshake (l.306-363): the first `k_welcome` sets `local_id = decodeWelcomeAgentId(...)` (l.311) and `event_generation = decodeWelcomeMapGeneration(...)` (l.319), unconditionally, and builds the client.
  - `adopt_session_info` (l.239-273): on an announced map change while a client exists, `client.reset()`, `local_id = k_unspawned_agent_id`, `awaiting_map_welcome = true` (l.265-266).
  - Main loop: l.558 `reliable_restart_pending = connection_lost || map_wait_hello_sent`; l.967 `map_wait_hello_sent = true` (a re-Hello while awaiting); l.979 `connection_lost = true` (liveness).
  - **The `k_welcome` case** (l.579-707):
    - `WorldState world = decodeWelcomeWorld(datagram); world_ns = toNanos(world.tick); new_generation = decodeWelcomeMapGeneration(datagram) != event_generation;`
    - stale (`break`) when `!connection_lost && !awaiting_map_welcome && !new_generation && world_ns <= last_welcome_ns`;
    - otherwise `was_reconnect = connection_lost; was_map_change = std::exchange(awaiting_map_welcome, false) || new_generation; map_wait_hello_sent = false;`;
    - `if (connection_lost) { printf("[net] reconnected\n"); connection_lost = false; replay.clearLive(); }`;
    - `event_generation = <generation>; last_welcome_ns = world_ns; first_real_id = local_id == k_unspawned_agent_id && new_local_id != k_unspawned_agent_id; local_id = new_local_id;`;
    - then the rebuild, which reads `was_reconnect`, `was_map_change`, `first_real_id`, `world_ns`.
  - **`k_game_events`** (l.853): `if (decodeGameEventsMapGeneration(datagram) != event_generation) break;`.
  - l.1207 passes `event_generation` to `recordDeducedBounces`.
  - The issue link is the `// ISSUE 26-09-26-11 ...` line above `runClientThread` (l.135).
- **`tests/stress/stress_client.cpp`** `processDatagrams` (l.348-):
  - **`k_welcome`** (l.380-478):
    - always `m_event_generation = generation` and `m_intake.setMapGeneration(generation)`;
    - on a new generation, `m_tally_parts`, `m_tally_records` and `m_agent_loadouts` are cleared;
    - an unspawned id runs the join and respawn state machine (`k_connecting` to `k_joining`/`k_spawning`; `k_playing` to `k_respawning` with `++m_metrics.deaths`);
    - a spawned id is dropped only when `m_client && id == m_agent_id && !new_generation && toNanos(world.tick) == m_last_welcome_tick_ns`, then adopted: tick, `m_agent_id`, weapon, `m_server_tick_ns`, merge with the last snapshot when `m_client && !new_generation`, client rebuild, loadouts, overrides, state.
  - **`k_game_events`** (l.529-531): dropped when `generation != m_event_generation`.
  - Members in `stress_client.hpp`: `m_event_generation` (l.170), `m_last_welcome_tick_ns = -1` (l.172), `m_agent_id`; `// ISSUE 26-09-26-11` at l.112.
  - The stress client has no outage or reconnect handling. `m_agent_id` is also read at l.293-296 and l.535.
- **Host:** `GameHost::m_map_generation` starts at 0 (`game_host.hpp` l.778) and is raised by each map change (`game_host.cpp` l.610). The first Welcome of a session therefore carries generation 0.
- **Deps:** `tests/stress:stress_client` depends on `//src/unbound/client:*`, `//src/unbound/net:*`; `//tests` edges are not rule-checked (`scripts/depgraph.py` queries `//src`, `//unbound`, `//tools`, `//third_party`). `k_unspawned_agent_id` is in `net/messages.hpp`.

## Design

```cpp
// src/unbound/session/joiner_link.hpp
// A joining client's link to its host: which world it holds, and the rules by which a Welcome
// replaces it and a game-event batch belongs to it. Shared by the session's joining client and
// the stress client.

/// \brief What a joining client knows about the world it holds and why the next Welcome may
///   replace it. The thread sets connection_lost, awaiting_map_welcome and map_wait_hello_sent;
///   adoptWelcome clears them and sets the rest.
struct JoinerLink {
    std::uint32_t map_generation = 0;  ///< the generation of the last adopted Welcome
    std::int64_t last_welcome_ns = -1;  ///< its world tick (ns); -1 before the first
    std::uint64_t local_id = k_unspawned_agent_id;  ///< the agent id the client plays
    bool connection_lost = false;       ///< a declared outage: the host went silent
    bool awaiting_map_welcome = false;  ///< an announced map change dropped the held world
    bool map_wait_hello_sent = false;   ///< a re-Hello went out while awaiting that Welcome
};

/// \brief The three facts of a k_welcome that decide its adoption.
struct WelcomeFacts {
    std::uint64_t agent_id = k_unspawned_agent_id;  ///< decodeWelcomeAgentId
    std::uint32_t map_generation = 0;               ///< decodeWelcomeMapGeneration
    std::int64_t world_tick_ns = 0;                 ///< toNanos(decodeWelcomeWorld(...).tick)
};

/// \brief How an adopted Welcome replaces the held world.
struct WelcomeAdoption {
    bool was_reconnect = false;   ///< adopted while connection_lost
    bool was_map_change = false;  ///< adopted while awaiting_map_welcome, or of a new generation
    bool first_real_id = false;   ///< local_id went from k_unspawned_agent_id to a real id
    /// \brief Whether the client keeps what it knows of the world it held (merges the Welcome
    ///   with its last snapshot, keeps cached loadouts and mine edges): neither a reconnect nor a
    ///   map change.
    [[nodiscard]] bool keepsWorld() const { return !was_reconnect && !was_map_change; }
};

/// \brief Decides whether `welcome` replaces the world `link` holds, and updates `link` when it
///   does.
/// \detail A Welcome is stale, and nullopt is returned with `link` unchanged, exactly when all
///   of these hold:
///   - `!link.connection_lost`;
///   - `!link.awaiting_map_welcome`;
///   - `welcome.map_generation == link.map_generation`;
///   - `welcome.world_tick_ns <= link.last_welcome_ns`.
///   That is a UDP duplicate or reorder of an already adopted world.
///   Otherwise it is adopted:
///   - the result has `was_reconnect = link.connection_lost`;
///   - `was_map_change = link.awaiting_map_welcome || welcome.map_generation !=
///     link.map_generation`;
///   - `first_real_id = link.local_id == k_unspawned_agent_id && welcome.agent_id !=
///     k_unspawned_agent_id`;
///   - `link` becomes {welcome.map_generation, welcome.world_tick_ns, welcome.agent_id, false,
///     false, false}.
///   A declared outage or a pending map Welcome accepts any tick, since a restarted host's or a
///   new map's clock starts near zero. So does a new generation. An unspawned-id Welcome is
///   decided by the same rule. Pure.
[[nodiscard]] std::optional<WelcomeAdoption> adoptWelcome(JoinerLink& link,
                                                          WelcomeFacts const& welcome);

/// \brief Whether a k_game_events batch stamped `map_generation` belongs to the world `link`
///   holds: `map_generation == link.map_generation`. A batch of another generation is one the
///   host's reliable stream still resends from a map it has changed away from. Pure.
[[nodiscard]] bool acceptsGameEvents(JoinerLink const& link, std::uint32_t map_generation);
```

- Target `cc_library(name = "joiner_link", srcs, hdrs, public, deps = ["//src/unbound/net:messages"])`, BUILD comment "# A joining client's Welcome and map-generation rules, shared by the session's joining client and the stress client."

### `client_session.cpp`

- Replace the five pre-loop declarations with `JoinerLink link;` at l.188's place. After the handshake, l.403 becomes `link.last_welcome_ns = toNanos(client->state().tick);`. The l.532 declaration goes. Each comment above a removed declaration moves above the `link` declaration, in the same order.
- Every other use of the six names becomes `link.<field>`: `local_id`, `map_generation` (for `event_generation`), `last_welcome_ns`, `connection_lost`, `awaiting_map_welcome`, `map_wait_hello_sent`. That includes the handshake's two assignments, `adopt_session_info`, the receive loop, the liveness check, the request sites, l.1207, and every read of `local_id`.
- The `k_welcome` case's decision becomes:
  ```cpp
  WorldState world = decodeWelcomeWorld(datagram);
  std::int64_t const world_ns = toNanos(world.tick);
  std::optional<WelcomeAdoption> const adoption = adoptWelcome(
      link, WelcomeFacts{decodeWelcomeAgentId(datagram), decodeWelcomeMapGeneration(datagram),
                         world_ns});
  if (!adoption) break;
  bool const was_reconnect = adoption->was_reconnect;
  bool const was_map_change = adoption->was_map_change;
  bool const first_real_id = adoption->first_real_id;
  if (was_reconnect) {
      std::printf("[net] reconnected\n");
      replay.clearLive();
  }
  setClientReplayViewer(replay, link.local_id);
  ```
  - The rest of the case keeps its statements, with `local_id` read as `link.local_id`.
  - The case's explanatory comments stay, except the ones that described the deleted assignments. Their content is now `adoptWelcome`'s Doxygen; one line points there: "// Staleness, reconnect and map change: adoptWelcome (session/joiner_link.hpp)."
  - `snapshot_intake.setMapGeneration(decodeWelcomeMapGeneration(datagram))` stays as written.
- `k_game_events`: `if (!acceptsGameEvents(link, decodeGameEventsMapGeneration(datagram))) break;`.
- Behaviour: unchanged. The rule above is the old inline rule, field for field, and the order of the side effects (print, `clearLive`, viewer) is the same.
- Delete the `// ISSUE 26-09-26-11` line.
- `session:client_session` gains `:joiner_link`.

### `stress_client.{hpp,cpp}`

- Replace `m_agent_id`, `m_event_generation` and `m_last_welcome_tick_ns` with `JoinerLink m_link;`. Reads become `m_link.local_id` (l.293-296, l.535) and `m_link.map_generation`.
- The `k_welcome` case:
  ```cpp
  std::uint64_t const id = decodeWelcomeAgentId(datagram);
  WorldState world = decodeWelcomeWorld(datagram);
  std::optional<WelcomeAdoption> const adoption = adoptWelcome(
      m_link, WelcomeFacts{id, decodeWelcomeMapGeneration(datagram), toNanos(world.tick)});
  if (!adoption) break;
  m_intake.setMapGeneration(m_link.map_generation);
  if (adoption->was_map_change) { m_tally_parts.clear(); m_tally_records.clear(); m_agent_loadouts.clear(); }
  if (id == k_unspawned_agent_id) { <today's state-machine branch, unchanged> }
  else { <today's spawned branch without the duplicate check and without the m_last_welcome_tick_ns and m_agent_id writes; the merge condition `m_client && !new_generation` becomes `m_client && adoption->keepsWorld()`> }
  ```
- `k_game_events`: `if (!acceptsGameEvents(m_link, generation)) break;`.
- Delete the `// ISSUE 26-09-26-11` line in `stress_client.hpp`.
- `tests/stress:stress_client` gains `//src/unbound/session:joiner_link`.
- **Behaviour changes in the stress client** (accepted by the developer; the stress client has no outage, so `connection_lost` and `awaiting_map_welcome` stay false):
  1. A spawned-id Welcome of the current generation whose tick is not newer than the last adopted one is dropped. Today only an exact duplicate with the same id was.
  2. Unspawned-id Welcomes are judged by the same rule. A duplicated death Welcome no longer runs the respawn transition twice, so `deaths` may count less.
  3. Unspawned-id Welcomes now set the last-Welcome tick.
  4. The generation and intake are no longer touched by a dropped Welcome. A dropped Welcome has the same generation, so this changes nothing.
  - The merge and loadout-clearing conditions are equal to today's for adopted Welcomes.

### Blast radius

- `joiner_link.hpp` is new; its users are `session:client_session` (rdeps: `app:main`, its test, `dist`) and `tests/stress:stress_client` (3).
- Size: 7 files: `joiner_link.{hpp,cpp}`, `src/unbound/session/BUILD.bazel`, `client_session.cpp`, `stress_client.{hpp,cpp}`, `tests/stress/BUILD.bazel`. Modules: `session`, `tests/stress`. About 35 to 50 coder turns (56 rewrites in `client_session.cpp`).

### Derived data

None (no wire, format or kernel change).

### Docs (orchestrator, on landing)

- MAP.md `### session`: add `joiner_link.hpp`. The `tests/stress` line notes it shares the joining client's Welcome rule.
- Delete issue 26-09-26-11 once the tests below land.
- Delete `PLAN-session-split-0-package.md` (the series ends here).
- PLAN-runway.md: series closed.

## Acceptance criteria

- `joiner_link.hpp` declares the sketch's names with its Doxygen.
- `grep -n '\bevent_generation\b\|\blast_welcome_ns\b' src/unbound/session/client_session.cpp` shows only `link.` accesses, or nothing for `event_generation`.
- `grep -nE '^\s*(std::uint64_t local_id|bool connection_lost|bool awaiting_map_welcome|bool map_wait_hello_sent)' src/unbound/session/client_session.cpp` prints nothing.
- `client_session.cpp`'s `k_welcome` case calls `adoptWelcome` once and contains no `world_ns <= ` comparison; its `k_game_events` case calls `acceptsGameEvents`.
- `stress_client.cpp` calls `adoptWelcome` and `acceptsGameEvents` once each. `stress_client.hpp` has no `m_event_generation`, `m_last_welcome_tick_ns` or `m_agent_id`.
- `grep -rn 'ISSUE 26-09-26-11' src tests` prints nothing.
- `bazel build //...`, `tools/run_tests.sh` (all existing client-session tests unchanged), `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.
- The stress harness still runs. The coder's last commit message gives one `stress_harness` run before and after (32 clients, default settings): deaths, snapshots applied, events received. Shifts are expected (Design, behaviour changes), not a failure.

## Test contract

New `src/unbound/session/joiner_link_test.cc`, `cc_test(name = "joiner_link_test")`.

- **`adoptWelcome`, fresh link** (`JoinerLink{}`) with a Welcome {real id, generation 0, tick 0}:
  - adopted, all flags false except `first_real_id`;
  - `link` becomes {0, 0, id, false, false, false}.
- **Staleness boundary**, after adopting {id, g, t}:
  - {id, g, t} is nullopt with `link` unchanged (duplicate);
  - {id, g, t − 1 tick} is nullopt (reorder);
  - {id, g, t + 1 tick} is adopted, `keepsWorld()` true, `first_real_id` false.
- **New generation:** {id, g + 1, a tick below t} is adopted, `was_map_change`, not `keepsWorld()`; `link.map_generation == g + 1` and `last_welcome_ns` equals the lower tick.
- **Declared outage:** with `link.connection_lost = true`, {id, g, a tick below t} is adopted, `was_reconnect` and not `was_map_change`; `link.connection_lost` false afterwards.
- **Pending map Welcome:** with `link.awaiting_map_welcome = true` and `local_id = k_unspawned_agent_id` (as `adopt_session_info` leaves it), {id, g, a tick below t} is adopted with `was_map_change` and `first_real_id`; `awaiting_map_welcome` false afterwards.
- **Both outage and pending:** both flags true.
- **`map_wait_hello_sent`:** cleared by any adoption, untouched by a stale Welcome.
- **`first_real_id` table:**
  - unspawned to real: true;
  - real to real (same or other id): false;
  - real to unspawned: false;
  - unspawned to unspawned: false.
  - The adopted `local_id` is the Welcome's in every row.
- **Unspawned-id Welcomes** follow the staleness rule: a duplicate is nullopt.
- **`keepsWorld()`** equals `!was_reconnect && !was_map_change` for all four combinations (construct `WelcomeAdoption` directly).
- **`acceptsGameEvents`:** true for the link's generation, false for any other, including after an adoption that changed it (the old generation is now false).
- **Smoke:** the existing `client_session_test` suites, among them `JoinFunnelBypassRegressionTest.AServerMapChangeDropsThenRebuildsThePredictingClientBodiless` and `SessionNetTest.RespawnMustNotResetTheReliableStream`, must pass unchanged. They drive the real client through a map change and a respawn Welcome.
- Do not test: the stress client's metrics, or the session thread's internals.

## Playtest steps

None new. P-NET steps covering reconnect and map change (`grep -n 'reconnect\|map change' docs/PLAYTEST.md`) remain the end-to-end check.

## Sequencing

1. Add `joiner_link.{hpp,cpp}` and its target. Builds.
2. `client_session.cpp`:
   - the `JoinerLink link;` declaration and the 56 rewrites;
   - the `k_welcome` decision through `adoptWelcome` and `k_game_events` through `acceptsGameEvents`;
   - delete the ISSUE line.
   - `tools/run_tests.sh`.
3. `stress_client.{hpp,cpp}` through the shared functions; `tests/stress/BUILD.bazel` dep; delete the ISSUE line. Build; one stress harness run before (on the parent commit) and after, numbers in the commit message.

Parallel runs:
- Runs alongside PLAN-session-split-9b-comments, which edits comments in `client_session_test.cc`, `client_session.hpp` and `src/unbound/session/BUILD.bazel`.
- The second to merge keeps both sides of `src/unbound/session/BUILD.bazel`.

## Out of scope / follow-ups

- Issue 26-11-04-15 (receiver loadout cache untestable; reconnect loadouts may meet a stale reliable mark): the loadout cache is the next candidate for the same treatment, shared by both clients.
- The reliable-restart skip (`reliable_restart_pending`) could join `JoinerLink` as a function of the link. Not needed for 26-09-26-11.
- The rest of the client's switch stays inline (developer's decision).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No preconditions: every input is valid.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (The rule was read field by field against l.591-626 and l.853 at 0f6e596; the stress client's against l.380-478 and l.529-531; use counts by grep.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan. (Host generation starts at 0, `game_host.hpp` l.778.)
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (The stress harness before/after run is the measurement of the accepted behaviour change.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle. (`session:joiner_link -> net:messages`; `tests/stress -> session` is unchecked and allowed.)
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit. (7 files.)
- [x] Simulation invariants in GUIDELINES.md hold. (No sim code.)
- [x] Acceptance criteria and test contract cover every "In" scope line. (Owners: the coder writes code and deletes the two links; the tester writes `joiner_link_test`; the orchestrator deletes the issue and plan 0.)
- [x] Open questions empty.
