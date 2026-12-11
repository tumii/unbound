# PLAN-wire-renumber: `k_actions` off the wire, and a dense `MessageType`

Status: ready
Pair: normal (two production edits and a one-commit enum change; the work is porting the tests that send raw `k_actions` to a host; a wire change, so not `low`)
Backlog source: docs/reports/2026-12-10-netcode-16v16-audit.md finding #48 (N70: "retired type numbers stay as holes ... dense renumber in the next wire bump, behind the Hello version") and §6 ("N70/N49 dense `MessageType` renumber: a wire change; fold it into plan C behind the Hello version"); the removal of `MessageType::k_actions` and the host's `k_actions` case once no client sends it (`PLAN-actions-in-inputs-a.md` and `-b.md`, out-of-scope bullets). It is the last net-layout change of the wire series, so the dense values and the series' other layout changes share one version cut.
Concept sources: none in guidance/ (transport). No deviation or under-playtest file applies.
Depends on: the whole wire series merged: `PLAN-wire-transport-a.md` to `-d.md`, `PLAN-wire-snapshot-a.md` and `-b.md`, `PLAN-actions-in-inputs-a.md` to `-c.md`. This is the last net-layout change of the series; after it the orchestrator cuts the one `k_game_versions` row (`docs/ORCHESTRATION.md` "Game version cut"). Series order: timing-visibility-a, timing-visibility-b, wire-snapshot-a, wire-transport-a, -b, -c, -d, wire-snapshot-b, actions-in-inputs-a, -b, -c, wire-renumber (this plan), lead-shedding. `PLAN-lead-shedding.md` changes no message and lands after this plan (its leaf step may land earlier).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After the series no client sends `k_actions` over the network (actions ride `k_inputs`), but the host still accepts it, local play with simulated ping still sends it, and the type values have five holes (four today, plus 22 from wire-transport-a) while the series appended five new types at the top. This plan closes the old path and makes the type values dense in the same version cut, without moving any type that recordings hold or that another game version reads.

## Scope

- In:
  - `k_actions` leaves the wire: the host's `k_actions` case is deleted (the type joins the host's never-received list); local play with simulated ping (`session/local_session.cpp`) carries the predicted tick's actions in its `k_inputs`. `k_actions` stays a recording-only message for `Recorder::recordOwnActions` (Design, "Why `k_actions` stays in the enum").
  - The dense renumber: every type valued above the type count moves into a hole, by one rule; `k_unassigned_message_types` is deleted; `messageType` checks only the range; the enum Doxygen states the density rule and the four values that never change, with `static_assert`s on them.
  - The tests that send a raw `k_actions` to a `GameHost` or a session, and the enum tests, ported.
- Out (non-goals and follow-ups):
  - Deleting `encodeActions`/`decodeActions` or the own-action records of `k_high` client recordings (they keep the replay files as they are).
  - Any other message layout; the reorder of types by direction or topic (it would move recorded types and break nothing else worth the churn).
  - The game version row: the orchestrator's, right after this plan.

## Current state

At `3f0aabf`, plus what the series' plans add (each one read for this plan):
- `src/unbound/net/messages.hpp:46-99` `MessageType`: values 1-47 with holes 9, 17, 19, 20 (`k_unassigned_message_types`, `:101-103`); `messageType` (`messages.cpp:159-168`) rejects 0, values at or above `k_num_messages`, and the holes. `k_num_messages` must stay at or below `k_fragment_tag` (0xFF, `net/fragment.hpp:24`; test `messages_test.cc:66-72`).
- The series: wire-transport-a retires 22 (`k_reliable_ack`); wire-transport-b adds `k_leave = 48`; wire-transport-c adds `k_stats_batch = 49`; wire-transport-d adds `k_roster_batch = 50` and `k_spawn_markers_batch = 51`. wire-snapshot-a/-b, actions-in-inputs-a/-b/-c, timing-visibility-a/-b and lead-shedding add and retire no type. So at this plan's start the enum has 46 members (values 1-51, holes 9, 17, 19, 20, 22).
- Values read across game versions: the Hello, type 1 (`messages.hpp:320-323`: "This layout (type byte 1, ...) is part of the version handshake and never changes, so a build of any version can read any other's"); the join refusal, type 29 (`:582-586`); the server browser's query and answer, `k_server_info_request = 12` and `k_server_info = 13` (`serve/config_server.cpp:76-83` prints "other version: ..." from another build's answer; the responders are registered by type byte at `session/host_session.cpp:205` and `session/dedicated_server.cpp:140`).
- Recorded types (`src/unbound/replay/stream_memory.cpp:9-38`): `k_roster` 11, `k_stats` 14, `k_session_info` 15, `k_hit_confirm` 16, `k_spawn_markers` 18, `k_match_state` 23, `k_sim_rules` 24, `k_chat_line` 27, `k_match_event` 28, `k_team_assigned` 31, `k_agent_loadouts` 36, `k_game_events` 39, `k_match_summary` 44; plus `k_actions` 37, written by `Recorder::recordOwnActions` (`replay/recorder.cpp:145-153`, `recorder.hpp:121-126`, `stream_memory.hpp:20-24`) into `k_high` client files. A `k_message` record is one datagram verbatim (`replay/replay_format.hpp`, `RecordKind`). Nothing in `src` or `tools` decodes the recorded own actions.
- `k_actions` senders after actions-in-inputs-b: no network client (the joined client and the stress client carry actions in `k_inputs`); `session/local_session.cpp:604-608` sends `encodeActions(predicted.actions)` over its in-process `LoopbackLink` beside `encodeInputs({predicted.controls})`, and `:613-616` decodes it and calls `server.queueActions(k_ego_agent_id, ...)`. The host's case: `server/game_host.cpp:1663-1673` today (actions-in-inputs-a routes it through its watermark helper); its never-received list `:1769-1798`; Doxygen `game_host.hpp:189-194`.
- Tests that send or decode `k_actions` (grep at `3f0aabf`): `net/action_messages_test.cc` and `replay/recorder_test.cc` (codec and records: unaffected), `net/net_session_test.cc` (feeds `GameServer::queueActions` directly: unaffected), and, through a host or a session, `net/client_actions_smoke_test.cc`, `net/moving_fire_smoke_test.cc`, `net/udp_session_test.cc`, `server/game_host_test.cc`, `server/go_live_mine_smoke_test.cc`, `server/round_ids_smoke_test.cc`, `server/settled_mine_linger_smoke_test.cc`, `server/snapshot_delta_test.cc`, `session/client_resend_smoke_test.cc`, `session/client_session_test.cc` (actions-in-inputs-b may already have ported some). Enum tests: `net/messages_test.cc:1270-1279` (holes rejected), `replay/recorder_test.cc:81-95` (skips holes).

## Design

Modules: `net` (`messages.{hpp,cpp}`), `server` (`game_host.{hpp,cpp}`), `session` (`local_session.cpp`). No BUILD change (`local_session` already depends on `:messages`, which carries the `k_inputs` codec).

### `k_actions` off the wire

- `GameHost`: the `k_actions` case is deleted; `MessageType::k_actions` joins the list of types the host never receives (a raw `k_actions` from any peer changes nothing). The `game_host.hpp:189-194` Doxygen names only `k_inputs` actions (with the blind window per tick run as actions-in-inputs-a words it).
- Local play with simulated ping (`local_session.cpp`): each predicted step sends one `k_inputs` datagram carrying `{predicted.controls}` and `predicted.actions` (actions-in-inputs-a's `encodeInputs(controls, actions, map_generation)` with generation 0, or whatever name that plan landed on `main`); the server side decodes it whole (`decodeInputsMessage`), queues every control as today, then, when the actions are not empty, `server.queueActions(k_ego_agent_id, actions)` as the `k_actions` branch does today. Every predicted step's actions are one tick's (at most `k_max_actions_per_message`), so `encodeInputs` always carries them all; the in-process link delays but never drops, so nothing is carried twice.
- `k_actions` Doxygen: "own authored actions in `k_high` client recordings only (`replay::Recorder::recordOwnActions`); clients send actions in `k_inputs`". `encodeActions`/`decodeActions` keep their contract.

Why `k_actions` stays in the enum instead of being deleted: `k_high` client recordings write the player's own actions as `k_actions` `k_message` records, and a `k_message` record is a typed datagram. Deleting the type would need a new record kind or would drop those records, a replay format change for data the wire cleanup does not need. As a recording-only type it costs one value and no code on the wire, like `k_stats`, `k_roster` and `k_spawn_markers` after wire-transport-c/-d.

### Dense values

Rule: with n members (`k_num_messages` excluded), the values must be exactly 1..n. Members valued above n move, in ascending order of their old value, into the unassigned values of 1..n, in ascending order. Every other member keeps its value. Expected moves (the enum the series leaves, n = 46):

| Member | Old | New |
|---|---|---|
| `k_poll_action` | 47 | 9 |
| `k_leave` | 48 | 17 |
| `k_stats_batch` | 49 | 19 |
| `k_roster_batch` | 50 | 20 |
| `k_spawn_markers_batch` | 51 | 22 |

`k_num_messages` becomes 47. If `main`'s enum differs when the coder starts, the coder applies the rule to it and lists the moves in the commit message.

- No moved member is recorded (all five are client-to-server or batch types, `isRecordedMessage` false), so every recorded type keeps its value and replay files keep their bytes. No pinned value (1, 12, 13, 29) can move: all lie below n.
- The enum is written in value order; the "N is unassigned" comments go. `k_unassigned_message_types` is deleted; `messageType` throws "net message: unknown type" exactly for 0 and values at or above `k_num_messages`.
- The enum Doxygen gains: "Values are dense: every byte in [k_hello, k_num_messages) names a member. k_hello (1), k_server_info_request (12), k_server_info (13) and k_join_refused (29) are read across game versions and never change. A wire change that retires a member moves the highest-valued member into the freed value, in a change that cuts a game version." The header asserts the four: `static_assert(toUnderlying(MessageType::k_hello) == 1)` and likewise 12, 13, 29.

### Public API sketch

`src/unbound/net/messages.hpp`:

```cpp
/// \brief ... (existing text), then:
/// \detail Values are dense: every byte in [k_hello, k_num_messages) names a member.
///   k_hello (1), k_server_info_request (12), k_server_info (13) and k_join_refused (29) are read
///   across game versions and never change. A wire change that retires a member moves the
///   highest-valued member into the freed value, in a change that cuts a game version.
enum class MessageType : std::uint8_t {
    k_hello = 1,
    // ... every member in value order; the five moves of the table above ...
    k_actions = 37,  ///< own authored actions in k_high client recordings only
                     ///< (replay::Recorder::recordOwnActions); clients send actions in k_inputs
    // ...
    k_num_messages,  ///< always keep unnumbered at back
};
static_assert(toUnderlying(MessageType::k_hello) == 1);
static_assert(toUnderlying(MessageType::k_server_info_request) == 12);
static_assert(toUnderlying(MessageType::k_server_info) == 13);
static_assert(toUnderlying(MessageType::k_join_refused) == 29);

/// \brief The type of a datagram.
/// \throws std::runtime_error ("net message: empty datagram") on an empty one, ("net message:
///   unknown type") when its first byte is 0 or at least k_num_messages.
MessageType messageType(std::vector<std::byte> const& datagram);
```

Removed: `k_unassigned_message_types`.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at `3f0aabf`: `//src/unbound/net:messages` 212 (142 tests), `//src/unbound/server:game_host` 64, `//src/unbound/session:local_session` 8. `messages.hpp` is edited once, in step 2; step 1 rebuilds only `game_host` and `local_session` dependents.
Size: 5 production files (`messages.hpp/.cpp`, `game_host.hpp/.cpp`, `local_session.cpp`) and up to 12 test files ported, modules `net`, `server`, `session`. Rough coder turns: 50-70.

### Derived data

- Kernel identity hash, `k_snapshot_format_version`: unchanged.
- Replay header and records: unchanged; no recorded type changes value; `k_high` files keep their `k_actions` own-action records.
- Net message layout: changed (five type values; `k_actions` no longer accepted by a host). Cross-build: two builds either side of this plan both still name 2650B and misread each other's polls, leaves and batches. This is the last net-layout change of the wire series: after it merges the orchestrator appends the one `k_game_versions` row (version, both kernel hashes, `k_snapshot_format_version`) per `docs/ORCHESTRATION.md` "Game version cut"; that row also covers what was already on `main` before the series (snapshot format 86, the shifted verdict reason bytes). No playtest build is handed out before that row.
- `docs/status/network.md`: the message-type sentence, if any, and "`k_actions` is record-only" (orchestrator).

## Acceptance criteria

1. `grep -rn "k_unassigned_message_types" src tests tools` finds nothing; `messageType` checks only `[k_hello, k_num_messages)`.
2. `messages.hpp` holds the four `static_assert`s and the density Doxygen; the enum is in value order with no gap; the commit message lists every moved member with its old and new value, and no recorded type (Current state) is among them.
3. `src/unbound/server/game_host.cpp` has no `case MessageType::k_actions` outside the never-received list and no call of `decodeActions`.
4. `src/unbound/session/local_session.cpp` calls neither `encodeActions` nor `decodeActions`, and queues the ego's actions from the decoded `k_inputs` datagram.
5. The `k_actions` comment says recording-only; `encodeActions`/`decodeActions` and `Recorder::recordOwnActions` are unchanged.

## Test contract

- `messageType`: every byte in [1, `k_num_messages`) is accepted and round-trips to the member of that value; 0, `k_num_messages` and 255 throw. Every encoder's datagram starts with its member's value (the existing per-message tests keep this).
- The four pinned members have their values (the `static_assert`s; a test need not repeat them).
- `GameHost` (LoopbackLink): a raw `k_actions` datagram (fire, valid seq) from an admitted joiner with an agent id spawns no round, produces no verdict and leaves the next snapshot part's `actions_received` unchanged; the same action carried in that joiner's `k_inputs` is taken (actions-in-inputs-a's tests keep covering it).
- Local play with simulated ping (`runPhysicsThread`, `simulated_ping_ms` 60, a spawned ego, as `local_session_test.cc` sets it up): the ego authors a weapon-slot switch; 2 s later the published ego still holds the new slot. (The client predicts the switch at once, but re-applies an action the server has not taken only until a snapshot is `k_action_late_window_ticks` (20) past its tick, `GameClient::applySnapshot`, `client/game_client.hpp:298-310`; after that only the server's state keeps it.)
- `recorder_test.cc` keeps covering `isRecordedMessage` over every value (it no longer skips holes; there are none).
- Must not be tested: the values of the moved members (only density and the four pins are the contract).

## Playtest steps

None: nothing a human can see changes (local play with a simulated ping fires as before; the test contract covers the path). No step is superseded.

## Sequencing

1. `k_actions` off the wire: delete the host's case and add `k_actions` to its never-received list, the `game_host.hpp` Doxygen; `local_session.cpp` on `k_inputs` actions; port the tests that send a raw `k_actions` to a host or a session to `k_inputs` (list them in the commit message). `messages.hpp` untouched. Builds and passes alone.
2. Shared header, one commit: the renumber by the rule, the enum Doxygen and comments (`k_actions` recording-only), the four `static_assert`s, `k_unassigned_message_types` deleted and `messageType` simplified; port `messages_test.cc:1270-1279` and `recorder_test.cc:81-95`.

Cannot run in parallel with any plan of the wire series (it must be the last of them) or with anything editing `messages.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the move table follows from the rule and the series' plans).
- [x] Every "Current state" claim is cited from code or a sibling plan read for this plan.
- [x] No geometric premise; derived data listed (replay unaffected, version row after this plan).
- [x] Playtest steps: none, none superseded.
- [x] No playtest or issue IDs introduced; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius counts measured with `bazel query` at `3f0aabf`.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
