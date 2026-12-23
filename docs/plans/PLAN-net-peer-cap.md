# PLAN-net-peer-cap: player places, spectator places, and a full server that always answers

Status: ready
Branch: feature/netcode-review
Pair: normal
Backlog source: none; piece NR-2 of `docs/plans/PLAN-RUNWAY-netcode-review.md`, findings L1 and L3 of `docs/reports/2026-12-22-netcode-review.md` (untracked, main checkout)
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

NR-2 is three plans, because one would touch about 20 source files in 7 modules:

1. this plan: the limits, the transport and the host's rules;
2. `PLAN-net-max-spectators.md`: the config key `max_spectators`, its sanity check and the wiring from config to host. It needs this plan;
3. `PLAN-net-input-lead-raise.md`: the client raises its input lead on reported late input. It is independent of the other two.

## Goal

A server can hold its players and a fixed number of spectators beside them.
The transport has room for all of them, so a player is never turned away because the transport ran out of peers below the configured player count.
A server without room always answers "the server is full"; today a client that meets a full transport gets silence.
A client can no longer make the host answer an unlimited number of pings.

## Scope

- In:
  - one place for the connection limits, and a transport cap derived from them;
  - `GameHost` knows player places and spectator places, admits by their sum, and never strands or disconnects a connected client because of a count;
  - the server info carries the spectator count and the spectator places;
  - a full transport answers a verified Hello with a reply the host sets;
  - a Hello without a nonce no longer holds a transport peer for ever;
  - `k_ping` answers are limited per joiner.
- Out:
  - the config key, the sanity check text, the browser text line, `ServeSettings` (`PLAN-net-max-spectators.md`). Until that lands both hosts run with 0 spectator places, which behaves exactly as today;
  - any other rate limit: name changes (`k_player_info`, issue 26-12-22-36), the `/ready` command (26-12-22-09), the admin attempts (26-12-22-08), `k_snapshot_ack`;
  - the size of a spectator-delay key at high player counts (issue 26-12-22-10);
  - a waiting queue for player places; first come, first served is the rule.

## Current state

**Transport.** `src/unbound/net/udp_channel.hpp`: `UdpChannel::k_max_peers = 72`, "Well past the player counts a prototype listen-server serves". `udp_channel.cpp`, `receive()`, after the token check and before `admitNewPeer`: `if (m_peers.size() >= k_max_peers) continue;`. The client gets nothing and keeps sending Hellos every 500 ms.
The move constructor and the move assignment list every member by hand.

**Host.** `src/unbound/server/game_host.cpp`:

- `configureServerInfo` clamps `max_players` to 0..`k_max_players_limit` (0 = no limit). `occupiedSlots()` = the listen host's ego plus every joiner. `serverInfo()` puts that into `player_count`.
- `onHello` refuses a new peer with `k_join_refused(k_server_full)` when `serverFull(serverInfo())`, then disconnects the peer. So `max_players` counts spectators and undecided joiners too.
- `handleDatagram`: a Hello of another game version is refused first and disconnected. A Hello of the right version without a nonce returns without an answer and without a disconnect, so its transport peer stays for the life of the server. 72 such Hellos lock a server.
- `case MessageType::k_ping` answers every ping.
- `playingTeam(joiner)`: the pending team of a joiner without an id; else its team unless it is `k_spectator_team`. In a teamless mode the team of a spawned joiner is 0, which counts as playing.
- `applyTeamRequest`, `applySpawnRequest`, `forceTeam` are the only ways a joiner gets a team or a first body, apart from the ladder (`m_server.isQueueEntrant`), whose entrants are promoted by the rules.
- `sendTeamAssigned(joiner, {k_spectator_team, forced = true})` puts the client's join funnel into watching (`ui::adoptForcedTeam`, `src/unbound/ui/join_flow.hpp`). `/force ... spectate` uses it today.
- `joinerTeam` answers `k_spectator_team` for a joiner without an id when `spectate_requested` is set.
- `TokenBucket` (`src/unbound/server/token_bucket.hpp`) with `k_team_request_burst` and `k_team_request_refill_ns` is the precedent for a per-joiner limit on host time.

**Client.** It shows "the server is full" for `k_join_refused(k_server_full)` during the handshake and after it (`src/unbound/session/client_session.cpp`). It sends one ping per 500 ms. So does the stress client.
Nothing changes on the client.

**Server info.** `ServerInfoData` and its codec are in `src/unbound/net/messages.{hpp,cpp}`. The decoder ignores bytes behind the version.

**What the report says and the code differs in.**

- L1 is right about the cap and the silence. Its sentence "64 players leave 8 observer places" is true for the transport only; the admission rule gives observers no places of their own, they use up `max_players`.
- L3 is right.
- The report misses the peer that a nonce-less Hello keeps.

### Every limit a connection count meets

| Limit | Value | Where | Effect on 136 connections |
|---|---|---|---|
| Transport peers | 72 | `net/udp_channel.hpp` `k_max_peers` | too small; this plan derives it |
| `max_players` range | 1..128 | `unbound/game/player_limit.hpp` `k_max_players_limit` | the basis of the sum |
| Counts in `k_server_info` | u8, 255 | `net/messages.hpp` `ServerInfoData` | fits; a `static_assert` holds it |
| Spectator list | 32 names, u8 total | `net/spectator_message.hpp` `k_max_listed_spectators` | fits; more than 32 are counted, not named |
| Rows of one roster, stats or marker set | 255 | `net/row_batches.hpp` `k_max_rows_per_set` | fits (136 connections and 32 bots are 168); rows of players who left are cut at 255 as today |
| Match summary rows | 64 | `net/messages.hpp` `k_max_summary_rows` | existing cut for longer lists; unchanged |
| Snapshot parts per tick | 255 (u8) | `net/messages.hpp` `SnapshotPartHeader` | bodies count, not connections; unchanged |
| Datagrams per `receive()` | 1024 | `net/udp_channel.hpp` | 136 clients send about 290 per tick |
| Admission windows | 256 pairs, 10 s | `net/udp_channel.hpp` | fits 144 joins inside one window |
| Query windows | 256 addresses, 1 s | `net/udp_channel.hpp` | independent of peers |
| Fragment memory per peer | 4 partials of at most 75,840 B, about 303 KB | `net/fragment.hpp` | 144 peers: about 44 MB, only under attack |
| Agent id | u64; projectile id = id << 32 plus a counter | `server/game_server` | no limit |
| Snapshot history, event rings | count ticks or bytes | `server/`, `net/` | independent of peers |
| Votes | u8, saturate at 255 | `game_host.cpp` `saturatedByte` | fits |
| Bots | 32 | `unbound/game/bot_limit.hpp` | never counted as players |
| Listen host's own ego | 1 place, no peer | `game_host.cpp` `occupiedSlots` | counts in `max_players`, needs no transport peer |
| Spectator-delay key | 75,840 B | `net/delay_stream.hpp` | open, issue 26-12-22-10 |

## Design

### Limits

`unbound/game/player_limit.hpp` stays a leaf without dependencies and gains `k_default_max_spectators`, `k_max_connections` and `spectatorPlaces`.

- `k_default_max_spectators = 8`: developer decision.
- `k_max_connections = k_max_players_limit + k_default_max_spectators = 136`: the largest player count with the default spectators always fits.
- `UdpChannel::k_max_peers = k_max_connections + k_spare_peers`, with `k_spare_peers = 8`, so 144. It is a compile-time bound. It needs no setter per session, because `GameHost` enforces the configured numbers and disconnects a refused peer at once. The spare peers let a Hello reach `GameHost` on a server filled to the maximum, so a version mismatch still wins over "full".

`//src/unbound/net:net` gains the dependency `//unbound/game:player_limit`. `scripts/dependency_rules.txt` already allows `net -> game`.

### Places

Let P be `max_players`, S the spectator places, and `connections` the listen host's ego plus every joiner.

- **Admission.** A new Hello is refused with `k_server_full` exactly when P > 0 and connections >= P + S. P = 0 stays "no limit".
- **Who holds a player place.** The listen host's ego, always, also while it watches. A joiner for which `playingTeam` has a value; a picked team without a body holds its place. A joiner with an id on the ladder (`isQueueEntrant`): a waiting duelist is a player.
- **Everybody else connected is a spectator**, a joiner that has not decided yet included.
- **Asking to spectate** is never refused because of a count. The total does not change. A ladder entrant that spectates keeps its ladder place (`GameServer::assignSpectator`) and so its player place: in a ladder mode only leaving frees a place. A duelist's request stays a forfeit with its own rule.
- **Asking for a player place** without holding one, while P > 0 and P or more places are held, is refused: the joiner becomes a spectator and is told so (below). It stays connected.
- **A holder** changing team or role is never refused.
- **A mode change** moves nobody because of counts. Places it frees go first come, first served. After a change into a ladder mode more than P places can be held until people leave.

With S = 0 nothing differs from today: connections never exceed P, so a joiner that asks for a place always finds one.

The refusal, one function `refusePlayerPlace(Joiner&)`:

1. clears `pending_team`, sets `pending_role` to `k_flex`, sets `spectate_requested`;
2. sends `k_players_full_line` with `sendServerLines`;
3. calls `sendTeamAssigned(joiner, {k_spectator_team, true})`.

Where it is called:

- `applyTeamRequest`, first thing, for `k_auto_team` and for a `k_join_team` whose team is `teamPlayable` under the running mode. Then return. A `k_join_team` naming a team the mode has not got keeps today's answer (class documentation, "Team request role": ignored, nothing sent).
- `applySpawnRequest`, before `placeSpawnRequest`, when the joiner has no id, no pending team and the mode has no teams. In a mode with teams the existing answer "pick a team first" stays. A `reserve_only` request is dropped whole: `refusePlayerPlace` is not called and nothing is sent. Any other request calls `refusePlayerPlace` and is then answered with `sendWelcome`, which ends the client's spawn retry.
- `forceTeam` returns false and sends nothing; `/force` then prints its existing "could not move that player to ..." line.

`resetTeamsForNewMode` needs no change.

### Server info

`ServerInfoData` gains `spectator_count` and `max_spectators`. With `seated = P > 0 ? min(held places, P) : held places`:

- `spectator_count = min(connections - seated, S)`
- `player_count = connections - spectator_count`

So watchers beyond S are shown on the player places they keep others from, and `player_count` never exceeds P. Both counts are clamped to 255.
`serverFull` compares sums, and `onHello` keeps calling it: one rule for the host and the browser.

Wire: two bytes behind the version. They are only written when the version is. An older reader ignores them; a shorter reply reads as 0 and 0. This goes beyond the runway's "join refusal only", because a browser cannot tell a full server without them. It touches neither the snapshot format nor the recordings.

### Full transport

`UdpChannel::setFullReply(bytes)` stores the reply. In `receive()`, at the peer cap check: when a reply is set and the latch filter is on, send it to the sender's address with `sendToAddress`, then drop the datagram as today. The check comes behind the token check, so only a verified address gets a reply, and the reply (5 bytes) is shorter than the Hello (16 bytes). Nothing can be amplified.
`runHostThread`, `runDedicatedServer` and the stress harness set it to `encodeJoinRefused(JoinRefusalReason::k_server_full)` beside `setLatchFilter`.

`GameHost::handleDatagram`: a Hello without a nonce from a peer that is no joiner disconnects that peer. From a joiner it is ignored as today.

### Pings

Each `Joiner` gets `TokenBucket ping_bucket{k_ping_burst, k_ping_refill_ns}`, taken with host time `m_ticks_since_start * k_physics_tick_ns`. No token: no pong. The datagram still counts as traffic for the timeout, because that is noted before the dispatch.

- `k_ping_refill_ns = 250'000'000`: twice the rate a client sends (one per 500 ms).
- `k_ping_burst = 8`: a client freezes after 3 s of silence, so at most about 7 pings can pile up behind a host stall.

The browser does not use `k_ping`; its queries have their own limit per address.

### Threads

None changed. `UdpChannel` and `GameHost` stay on the session thread. Bindings, map format, recordings: untouched.

### Public API sketch

`unbound/game/player_limit.hpp`:

```cpp
/// \brief Spectator places a server offers beside its player places unless configured otherwise.
inline constexpr int k_default_max_spectators = 8;

/// \brief The most connections (players and spectators) one session admits.
/// \detail The largest player count with the default spectator places always fits. The transport's
///   peer table (UdpChannel::k_max_peers) is sized from it.
inline constexpr int k_max_connections = k_max_players_limit + k_default_max_spectators;
static_assert(k_max_connections <= 255, "the server info counts connections in a u8");

/// \brief The spectator places a session really offers: `max_spectators`, lowered to what
///   k_max_connections leaves beside `max_players`. Players win.
/// \detail `max_players` counts as clamped to 0..k_max_players_limit. The result is
///   `max_spectators` clamped to 0..min(k_max_players_limit, k_max_connections - max_players).
///   Pure; total for every int.
[[nodiscard]] constexpr int spectatorPlaces(int max_players, int max_spectators);
```

`src/unbound/net/udp_channel.hpp`:

```cpp
/// \brief Peers beyond the largest session, so a Hello still reaches the host of a full one and
///   gets the host's own answer (another version, or full).
static constexpr std::size_t k_spare_peers = 8;
/// \brief At most this many concurrent peers on one server socket -- the bound on what a Hello
///   flood can allocate.
static constexpr std::size_t k_max_peers = k_max_connections + k_spare_peers;

/// \brief Server side: what a sender gets whose verified first datagram finds k_max_peers peers.
/// \detail Only with setLatchFilter on. A datagram that would open a new peer (right first byte,
///   the sender's own token) while k_max_peers peers exist is answered with `reply`, sent once to
///   its source address as one datagram without a token trailer; no peer opens, and it counts
///   neither as an admission nor as an admission drop. A datagram without the right token gets
///   only the challenge. Admitted peers are not affected. Without a reply set, or with an empty
///   one, such a datagram is dropped unanswered. A second call replaces the reply. The reply
///   survives a move of the channel.
/// \pre `reply` is at most k_max_datagram_bytes long, does not start with the fragment tag, and is
///   not a 9-byte datagram starting with 0x00 (a client would take that for a challenge).
void setFullReply(std::vector<std::byte> reply);
```

`src/unbound/net/messages.hpp`:

```cpp
struct ServerInfoData {
    // server_name, map_name as today
    /// Player places in use, watchers beyond `max_spectators` included.
    std::uint8_t player_count = 0;
    /// Player places; 0 = no limit.
    std::uint8_t max_players = 0;
    // version as today
    /// Spectator places in use (at most max_spectators), joiners that have not decided included.
    std::uint8_t spectator_count = 0;
    /// Spectator places beside the player places.
    std::uint8_t max_spectators = 0;
};

/// \brief Whether a server answering `info` refuses a new joiner: max_players > 0 and
///   player_count + spectator_count >= max_players + max_spectators (max_players 0 = no limit).
///   The rule GameHost's admission applies.
[[nodiscard]] constexpr bool serverFull(ServerInfoData const& info);

/// \brief k_server_info: the type byte, short-string server_name, short-string map_name,
///   u8 player_count, u8 max_players, then, only when `info.version` is set, u8 year, u8 week,
///   u8 letter (ASCII), u8 spectator_count, u8 max_spectators.
/// \detail decodeServerInfo reads spectator_count and max_spectators as 0 when fewer than two
///   bytes follow the version, and ignores bytes behind them. Without a version neither is
///   written, so both read as 0.
/// \pre `!info.version || isValidGameVersion(*info.version)`.
std::vector<std::byte> encodeServerInfo(ServerInfoData const& info);
```

New members of `ServerInfoData` go last, so positional initialisers keep their meaning. The doc of `decodeServerInfo` gets the `\detail` sentence on reading the two counts, so it is not only on the encoder.

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief The private line a joiner gets when it asks for a player place and none is free.
inline constexpr std::string_view k_players_full_line =
    "all player places are taken, you can watch";

/// \brief Pings a joiner may have answered at once before the rate below applies.
inline constexpr int k_ping_burst = 8;
/// \brief Host time that earns a joiner one more answered ping, up to k_ping_burst.
/// \detail A client sends one ping per 500 ms, half this rate.
inline constexpr std::int64_t k_ping_refill_ns = 250'000'000;

/// \brief Server-browser info and the session's places. (keep the existing text on name, map and
///   local_player_is_playing)
/// \detail `max_players` is clamped to 0..k_max_players_limit (0 = no limit). The spectator places
///   are spectatorPlaces(max_players, max_spectators). poll() admits a new peer while the
///   connections (the listen host's ego plus every joiner) are below their sum; with 0 spectator
///   places the connections alone are held to max_players.
void configureServerInfo(std::string server_name, std::string map_name, int max_players,
                         bool local_player_is_playing, int max_spectators = 0);

/// \brief The configured name, map and places with the live counts.
/// \detail connections = the listen host's ego plus every joiner. spectator_count = the smaller of
///   max_spectators and the connections that hold no player place (when more than max_players
///   places are held, the ones above count as holding none); player_count = the rest. So
///   player_count + spectator_count == connections, and player_count <= max_players when
///   max_players > 0. Counts stop at 255.
ServerInfoData serverInfo() const;
```

Class documentation of `GameHost`, new bullet "Player places" and one "Ping limit", which the tester reads:

```cpp
///   - Player places: a player place is held by the listen host's ego (always, also while it
///     watches), by a joiner on a team or with a pending team pick (team 0 of a teamless mode
///     included once it has an id), and by a joiner on the ladder of a ladder mode, which keeps
///     it while it spectates. Every other joiner is a spectator, one that has picked nothing yet
///     included. A k_spectate request is never refused because of a count. A joiner that holds no
///     place and asks for one (a k_join_team whose team is teamPlayable, a k_auto_team, or in a
///     mode without teams a non-reserve_only spawn request before it has an id or a team pick)
///     while max_players > 0 places or more are held stays connected and becomes a spectator: it
///     gets the private line k_players_full_line and k_team_assigned{k_spectator_team,
///     forced = true}, both reliable, and no team, id or body; a refused spawn request is also
///     answered with a Welcome. A reserve_only spawn request in the same case is ignored: nothing
///     is sent, no marker is set and the joiner stays as it was. The request may be repeated and
///     is granted once a place is free. A holder's own team or role change is never refused.
///     forceTeam on a joiner without a place returns false then and sends nothing. A mode change
///     moves nobody because of a count.
///   - Ping limit: a k_ping is answered with one k_pong while the joiner's own bucket has a token
///     (k_ping_burst, one more per k_ping_refill_ns of host time); one without is not answered but
///     still counts as traffic for the timeout. One joiner's pings never cost another's.
```

The poll() bullet changes "at max_players" to "at max_players plus the spectator places". The Hello bullet gains: "A Hello without a nonce from a peer that is no joiner is not answered and its peer is disconnected."
The doc of `forceTeam` names the new false case.

Private helpers in `GameHost`: `int heldPlayerPlaces() const`, `bool holdsPlayerPlace(Joiner const&) const`, `bool playerPlaceRefused(Joiner const&) const` (holds none, P > 0 and held >= P), `void refusePlayerPlace(Joiner&)`.

### Blast radius

Bazel was not run for this plan. Files that include each header, from `grep`:

| Header | Target | Including files |
|---|---|---|
| `unbound/game/player_limit.hpp` | `//unbound/game:player_limit` | 5, plus everything behind `udp_channel.hpp` from now on |
| `net/udp_channel.hpp` | `//src/unbound/net:net` | 25 |
| `net/messages.hpp` | `//src/unbound/net:messages` | 142; the widest one |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 70 |

The coder runs `bazel query 'rdeps(//..., <target>)' | wc -l` for the four in step 1 and puts the counts in the commit message. `messages.hpp` is edited in one step (3) only.

Size: 12 files (`player_limit.hpp`; `net/BUILD.bazel`, `udp_channel.{hpp,cpp}`, `messages.{hpp,cpp}`; `game_host.{hpp,cpp}`; one line each in `host_session.cpp`, `dedicated_server.cpp`, `stress_harness.cpp`; `server/BUILD.bazel` if a dependency is missing). Modules: game, net, server, with single lines in session. About 80 coder turns.

### Derived data

None. Snapshot format, recordings, kernel hash, maps, hold tables: unchanged. `docs/status/network.md` ("Admission") is the orchestrator's to update.

## Acceptance criteria

1. `UdpChannel::k_max_peers` is computed from `k_max_connections`; no other number bounds the peers.
2. `spectatorPlaces` is the only place where spectator places are lowered to fit; `configureServerInfo` uses it.
3. `onHello` refuses through `serverFull(serverInfo())`, as before; there is no second admission rule.
4. A caller that passes no `max_spectators` gets the admission, the counts and the team answers of today. The existing `game_host` tests pass unchanged, apart from tests that pinned the bytes of `k_server_info`.
5. No code path disconnects or releases a joiner because of a count.
6. All three hosts (listen, dedicated, stress harness) set the full reply.
7. Both move operations of `UdpChannel` carry the full reply.
8. The team, spawn and force paths share one predicate for "no free place".
9. `k_ping` is the only message this plan adds a limit to.

## Test contract

**`spectatorPlaces`.** A sum below, exactly at and one above `k_max_connections`; `max_players` 0, 1 and the limit; `max_spectators` negative, 0 and far above the range; `max_players` out of range on both sides. Relation: the result plus the clamped players never exceeds `k_max_connections`, and at the player limit the default spectators fit.

**`serverFull`.** Sum one below, at and above the limit; players below their places while the sum is reached; `max_players` 0 with any counts; both spectator fields 0 behaves as player_count against max_players.

**Server info codec.** Round trip with all fields; a version-less info reads 0 for both new fields; a reply cut directly behind the version, and one byte later, reads 0 for both and keeps the rest; extra bytes are ignored. The existing test that cuts bytes from the end has to follow the longer layout.

**`UdpChannel::setFullReply`** over loopback sockets (skip where no UDP exists, as the existing tests do):
- a verified Hello at `k_max_peers` peers gets exactly the reply, opens no peer and moves neither `admissions()` nor `admissionDrops()`;
- an unverified one gets the challenge only;
- without a reply set nothing comes back;
- admitted peers still get through while the table is full;
- after one `disconnect` the same sender is admitted;
- a moved channel still replies.

**`GameHost`** over the loopback link. P and S small, for example 2 and 1:
- admission: the joiner that makes connections equal P + S is admitted, the next is refused with `k_server_full`; the same on a listen host, where the ego counts; P = 0 refuses nobody; after one joiner leaves the next is admitted;
- undecided joiners and spectators fill the server as players do;
- with P places held, each of `k_join_team`, `k_auto_team` and, in a teamless mode, a first spawn request is refused as the class documentation says; the joiner still gets snapshots or its bodiless state afterwards, and the same request succeeds once a holder spectates or leaves (in a mode without a ladder);
- with P places held, a `k_join_team` naming a team the mode has not got: nothing is sent, the joiner stays as it was;
- a pending pick without a body holds a place;
- a holder switches team while every place is held;
- a player asks to spectate while S spectators exist: granted;
- `forceTeam` on a spectator with every place held: false, no message; on a holder: true;
- a ladder mode: a waiting entrant holds a place, also after it asked to spectate;
- `serverInfo()`: the sum equals the connections in every state above; `player_count <= max_players`; watchers beyond S appear in `player_count`; with S = 0 every connection is in `player_count`;
- another game version on a full server: refused with the version reason;
- a nonce-less Hello from a stranger: the link's `disconnect` is called for that peer and nothing is sent; from a joiner: the joiner stays;
- pings: a burst of `k_ping_burst` is fully answered, the next in the same tick is not; one more is answered after `k_ping_refill_ns`; one ping per 500 ms is always answered; a flooding joiner does not reduce another's pongs; a joiner that only sends pings over its limit is not timed out.

**Smoke.** Over real loopback UDP, a `GameHost` with P = 1 and S = 1: two clients join, one plays, the second asks for a team and is told to watch, a third is refused as full, the query responder's answer satisfies `serverFull`.

Must not be tested: the values 8, 136, 144, the ping constants, the private helpers, the order of the line and the team message.

## Playtest steps

None. The rules are covered by the test contract. What a refused player sees is P-NET-58 of `PLAN-net-max-spectators.md`, because the shipped hosts offer no spectator places before that plan.

## Sequencing

Each step builds and leaves the tree green.

1. `player_limit.hpp`: constants and `spectatorPlaces`; correct its file comment and the comment of `k_max_players_limit` where they call it the admission bound. Run the four `rdeps` counts.
2. `net`: BUILD dependency, `k_spare_peers`, `k_max_peers`, `setFullReply` with both move operations, the reply in `receive()`. The class comment gains one bullet.
3. `messages.{hpp,cpp}`: the two fields, codec, `serverFull`. Adjust the existing codec test that cuts bytes from the end if it fails.
4. `game_host`: `configureServerInfo`, `serverInfo`, the helpers and the three refusal places, documentation. Then the nonce-less Hello. Then the ping bucket. Three commits.
5. `setFullReply` in `host_session.cpp`, `dedicated_server.cpp` and `tests/stress/stress_harness.cpp`.

Not in parallel with any plan that edits `game_host.{hpp,cpp}` (NR-1, NR-3, NR-5). Can run beside `PLAN-net-input-lead-raise.md`: the two share only a comment line in `messages.hpp` and separate places in `stress_harness.cpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; no probe needed. Derived data: none.
- [x] Playtest steps: none needed here.
- [x] Issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge violates the rules (`net -> game` is allowed); no include cycle.
- [x] Blast radius from `grep`; the `rdeps` counts are the coder's step 1, because Bazel may not run while this is planned.
- [x] Simulation invariants hold: the simulation is not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
