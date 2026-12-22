# PLAN-spectator-list-wire: every client knows who is watching

Status: ready
Pair: normal
Backlog source: docs/plans/PLAN-RUNWAY-spectating.md, follow-up "Spectators on the scoreboard" (developer, 2026-12-22)
Concept sources: none (no `guidance/` row covers a spectator list)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The server tells every client how many people watch the match and their names, including joiners that never spawned.
Today such a joiner has no agent id and is in no roster or stats row, so nobody can see that it is there.
This plan carries the list to `SessionView::spectators`; `PLAN-scoreboard-spectators.md` draws it.

## Scope

- In: the data type, the message `k_spectators`, sending it, recording and replaying it, and `SessionView::spectators` on a joined client, a listen host and in a replay.
- Out: anything drawn; the roster, stats and spawn-marker messages; `CommandPlayer`s (joiners without an id stay untargetable by chat commands); local play and the tutorial (their list stays empty); restating after a full reliable outbox (this message is plain and convergent).

## Current state

Read on `main` at e7b2db4e3.

- `GameHost::roster()` (`src/unbound/server/game_host.cpp:523`) skips a joiner without `agent_id` or `identity`. `Joiner::agent_id` is unset until the first spawn request (`game_host.hpp`, `struct Joiner`). `m_joiners` is in join order (`push_back`, `game_host.cpp:1793`).
- `GameHost::commandPlayers()` (`game_host.cpp:777`) has the name rule reused here: the identity's name when not empty, else `GameServer::nameOf`.
- `tick()` (`game_host.cpp`, from "Roster: when it changed") sends the convergent messages: on change and on every `k_roster_rebroadcast_ticks` (200) tick. `feedRecord` hands a datagram to the record feed and, with a spectator delay, to the `DelayRing`. `sendToLiveJoiners` (`game_host.cpp:1027`) skips delayed joiners.
- The answer to a Hello sends the roster batches at `game_host.cpp:1846` and the spawn markers behind `if (!joiner->delayed)`.
- `GameHost::convergentGroup()` (`game_host.cpp:2634`) is six datagrams, `k_sim_rules` last.
- `replay::isConvergentMessage` (`src/unbound/replay/stream_memory.cpp`) lists those six types. The recorder, `StreamMemory` and `DelayRing` all classify through it.
- `SpoolPublisher::publish` (`src/unbound/session/session_feed.cpp`) clears roster, stats and markers, then applies the convergent datagrams through `applyViewMessage`. It serves replays, the rewind, the kill-cam and the delayed picture.
- `client_session.cpp` `isUnorderedMatchMessage` names the plain live messages a delayed client drops.
- `MessageType` ends with `k_delay_state = 49` (`src/unbound/net/messages.hpp`). The only exhaustive switch over it is `GameHost::handleDatagram`.
- `src/unbound/net/delay_stream.{hpp,cpp}` is the precedent for a codec in a leaf file of its own.

## Design

**Who is on the list.** Everyone connected who has no row in a team block:

- the host's ego, only on a listen host (`m_local_player_is_playing`) and only while `teamOf(k_ego_agent_id) == k_spectator_team`;
- a joiner with an agent id, while its team is `k_spectator_team`; an entrant waiting in a ladder queue is on that team and therefore listed;
- every joiner without an agent id, whatever it asked for: it has no scoreboard row until its first spawn, so one that picked a team and still chooses its spawn is listed too.

Bots are never listed. Order: the ego, then joiners in join order.

**One datagram.** `u8 type | u8 total | u8 listed | listed x (u8 length, bytes)`.
At most `k_max_listed_spectators` = 32 names, so the longest datagram is 3 + 32 x 33 = 1059 bytes, inside `k_max_whole_payload_bytes` (1192).
`total` is the true number: `k_max_players_limit` is 128, plus the host 129, which fits the u8.
No batches and no set numbers: a whole list replaces the previous one and a lost one heals within 200 ticks.

**When it is sent.** In `tick()`, directly after the roster block: encode `spectators()` every tick and compare with `m_last_spectators_bytes`. On a difference or on a convergent tick: `feedRecord`, `sendToLiveJoiners`, store. There is no dirty flag, so no call site can forget to set one.
The answer to a Hello sends it right after the roster batches, behind `!joiner->delayed`.

**Delayed joiners** do not get it live: a name that disappears tells that somebody joined a team. They get it through the delay batches, because the ring records what `feedRecord` gets. A joiner that turns live has the live list within 200 ticks; no send is added to the live sequence.

**Client.** `case k_spectators`: `session_view.setSpectators(decodeSpectators(datagram))`, then `replay.clientMessage(datagram)`. `isUnorderedMatchMessage` also returns true for it.
**Host.** `session_view.setSpectators(host.spectators())` beside `setRoster` in `host_session.cpp`.
**Replay, rewind, kill-cam, delayed picture.** `isConvergentMessage` includes the type; `publish` clears the list beside `setRoster({})`; `applyViewMessage` sets it.

Threads: unchanged; the list lives on the session thread and reaches the render thread inside the published `SessionView`.
Config, keys, map format: none.

### Public API sketch

`unbound/state/spectator_list.hpp` (new, target `//unbound/state:spectator_list`, shape of `:agent_identity`):

```cpp
/// \brief Who watches the match: how many people, and the names of the first of them.
/// \detail `total` counts everyone watching; `names` holds at most the first
///   k_max_listed_spectators (net/spectator_message.hpp) of them, so it may be shorter than
///   `total`. A default list is empty: nobody watches, or the session does not say.
struct SpectatorList {
    std::uint8_t total = 0;
    std::vector<std::string> names;
    bool operator==(SpectatorList const&) const = default;
};
```

`src/unbound/net/spectator_message.hpp` (new, with `.cpp`, target `//src/unbound/net:spectator_message`):

```cpp
/// \brief The most names one k_spectators datagram carries.
inline constexpr std::size_t k_max_listed_spectators = 32;

/// \brief A k_spectators datagram: `u8 type | u8 total | u8 name count`, then per name `u8 length`
///   and that many bytes. Pure.
/// \pre list.names.size() <= k_max_listed_spectators, list.names.size() <= list.total, and every
///   name is at most k_max_player_name_bytes long.
[[nodiscard]] std::vector<std::byte> encodeSpectators(SpectatorList const& list);

/// \brief The list encodeSpectators wrote, equal to the encoded one.
/// \throws std::runtime_error on another message type, a datagram that ends inside the two counts
///   or inside a name, a name count above k_max_listed_spectators or above `total`, or a name
///   length above k_max_player_name_bytes. Bytes after the last name are ignored.
[[nodiscard]] SpectatorList decodeSpectators(std::vector<std::byte> const& datagram);
```

`messages.hpp`: `k_spectators = 50,  ///< server -> client: who watches (net/spectator_message.hpp)` before `k_num_messages`.

`GameHost`:

```cpp
/// \brief Everyone connected who has no row in a team block of the scoreboard.
/// \detail In this order: the host's ego (listen host only) while it is on k_spectator_team, then,
///   in join order, every joiner whose agent is on k_spectator_team (a waiting ladder entrant
///   included) and every joiner without an agent id, also one that has picked a team and not
///   spawned yet. Bots are never listed. `total` counts them all; `names` holds the first
///   k_max_listed_spectators. A name is the announced identity's; when that is missing or empty,
///   GameServer::nameOf for one with an agent id; when that is empty too, "unnamed". Names are cut
///   to k_max_player_name_bytes bytes.
///   tick() sends it as k_spectators to every joiner that is not delayed, and to the record feed,
///   when its encoding differs from the last one sent and on every k_roster_rebroadcast_ticks
///   tick. A Hello from a joiner that is not delayed is answered with it, after the roster.
[[nodiscard]] SpectatorList spectators() const;
```

`SessionViewBuilder` and `SessionView`:

```cpp
/// \brief Replaces `SessionView::spectators` with a fresh shared_ptr over `list`.
void setSpectators(SpectatorList list);

/// Who watches the match, as the server says (GameHost::spectators). Empty in local play and the
/// tutorial. In a replay, a rewind and a delayed picture it is the list of the shown moment.
std::shared_ptr<SpectatorList const> spectators = std::make_shared<SpectatorList const>();
```

Existing Doxygen to correct in the same change:

- `game_host.hpp`: `k_roster_rebroadcast_ticks` ("every one of the six" becomes seven), "Delayed joiners" (`k_spectators` joins what such a joiner does not get), and `setRecordFeed` (the convergent group ends `..., k_sim_rules, k_spectators`).
- `stream_memory.hpp`: "the six convergent types" becomes seven.
- `session_feed.hpp`: `applyViewMessage` gets `k_spectators -> setSpectators`.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `net/messages.hpp` (one enum member) | `//src/unbound/net:messages` | 285 |
| `replay/stream_memory.hpp` (comment) | `//src/unbound/replay:recorder` | 176 |
| `shell/session_datums.hpp` (one field) | `//src/unbound/shell:session_datums` | 158 |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 105 |
| `session/session_view.hpp` | `//src/unbound/session:session_view` | 79 |

The two widest edits are one member each and land together in step 1.
Size: 3 new files, about 11 changed ones plus BUILD files, in net, server, replay and session; the edits outside net and server are one to three lines each. About 80 coder turns.

### Derived data

- `WorldState` and the snapshot layout do not change: the kernel hash and `k_snapshot_format_version` stay.
- The wire and the recorded stream gain a message. The game version is not cut here (docs/ORCHESTRATION.md, "Game version cut"). That rule looks at `messages.cpp`, which this plan does not touch, so the orchestrator has to count this change as a net message layout change by hand at the next cut.
- A replay recorded before this change plays and shows an empty list.
- `scripts/dependency_rules.txt`: net, server, session and shell already may depend on state; no new edge.

## Acceptance criteria

1. `GameHost::spectators()` follows its Doxygen for each kind of member named there.
2. No send site delivers a live `k_spectators` to a delayed joiner; a delayed client drops one that arrives anyway.
3. `convergentGroup()` ends with `k_spectators`, and `isConvergentMessage(k_spectators)` is true.
4. A joined client, a listen host and a replay publish the list in `SessionView::spectators`; `SpoolPublisher::publish` clears it before it applies the convergent datagrams.
5. `net/messages.cpp` is unchanged; the codec is in `net/spectator_message.cpp`.
6. Every Doxygen passage named under "Existing Doxygen to correct" is corrected.

## Test contract

- `encodeSpectators` / `decodeSpectators`: round trip of an empty list, one name, an empty name, a name of exactly `k_max_player_name_bytes`, `k_max_listed_spectators` names, and `total` above the name count. The longest list stays within `k_max_whole_payload_bytes`. Throws on: another type, each truncation point, a name count one above the maximum, a name count above `total`, a name length one above the maximum. Trailing bytes are ignored.
- `GameHost::spectators`: a joiner after its Hello and before any request; one that asked to spectate; one that picked a team and has not spawned (listed), then spawned (gone); a spawned one that goes to spectate (back on the list); a disconnected one (gone); a bot (never listed); the ego on a listen host while spectating and while playing; the ego of a dedicated host (never listed); a joiner without an identity ("unnamed"); more watchers than `k_max_listed_spectators` (`total` is the true number, `names` is capped).
- Sending: a live joiner gets the message in answer to its Hello, on the tick after a change, and at least once in any `k_roster_rebroadcast_ticks` ticks without a change. A delayed joiner gets none outside a delay batch, and the list is in its batches.
- `applyViewMessage`: sets the list; a malformed datagram changes nothing and does not throw.
- Existing expectations that change by contract: the convergent sets in `replay/recorder_test.cc` and `server/game_host_record_feed_test.cc` gain `k_spectators` (last in the feed order). The convergent list in `session/local_record_test.cc` stays as it is, because local play feeds no `k_spectators`. In `server/game_host_delay_stream_test.cc` the type joins what a delayed joiner never gets plainly.
- Smoke: a host with one playing and one never-spawned joiner over a loopback link; the playing client's published view lists the other by name; the recording of that host, played back, shows the same list.
- Do not test: the value 50 of the type, `m_last_spectators_bytes`, how often `spectators()` is evaluated.

## Playtest steps

None: nothing is drawn. `PLAN-scoreboard-spectators.md` carries the step.

## Sequencing

Each step builds on its own.

1. `unbound/state/spectator_list.hpp` with its target; `k_spectators` in `messages.hpp`, and its case in the "a host never receives them" group of `GameHost::handleDatagram`; `SessionView::spectators`; `SessionViewBuilder::setSpectators`; the BUILD deps of `session_datums` and `session_view`.
2. `net/spectator_message.{hpp,cpp}` with its target.
3. `GameHost::spectators()`, the `tick()` block, the Hello answer, `convergentGroup()`, the Doxygen, and `isConvergentMessage` with its comment. These go in one commit, so that no build feeds a type the recorder drops.
4. `applyViewMessage`, the clear in `publish`, the client case, `isUnorderedMatchMessage`, and `host_session.cpp`.

It cannot run in parallel with a plan that touches `game_host.*`, `messages.hpp` or `client_session.cpp`.

## Out of scope / follow-ups

- Next: `PLAN-scoreboard-spectators.md` draws the list and needs this plan merged.
- After that: the large scoreboard during play (runway follow-up, no plan yet).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data is listed.
- [x] No playtest step; the follow-up plan carries it.
- [x] No "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; shared-header edits are step 1.
- [x] Simulation invariants hold (the sim is not touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
