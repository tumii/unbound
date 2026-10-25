# PLAN-harden-net-session: harden the net session for Internet play

Status: ready
Pair: normal
Backlog source: `docs/backlog/FIX3-harden-net-session.md`, quoted:
> "Goal: A stranger on the Internet cannot crash a session (the per-address admission token already keeps a forged Hello from taking a slot), and no message silently outgrows a datagram at 8-16 players."
> "Absorbs: 26-09-26-07, 26-07-19-04, 26-08-03-06, 26-08-04-01. Also: PLAN-ship-v0 gating row 10 (MTU); PLAYTEST P-NET-01, P-NET-10."
> "Decide first: Does v0 ship to the open Internet [...] or only to trusted LAN/friends [...]?"

Developer decisions in the planning session (2026-10-25):
1. v0 ships to the open Internet: this plan gates the ship (PLAN-ship-v0 row 10).
2. MTU: fragmentation inside `UdpChannel`, not per-message splitting.
3. Chat: rate limit (server-enforced, client greys the field) and the team backlog for an early joiner. Mute stays in the issue.
4. Join refusal: shown in the in-game connecting box and in the browser panel (Connect greyed for a full server).

Concept sources: `guidance/unbound - netcode.csv` row ",filter-based approach (server),server receives incremental updates [...] includes sanity check inherently (last state + dt gives reachable next state...)". The decode range checks are the coarse, wire-level form of that sanity check. `guidance/unbound - core features.csv` row ",private server hosting,competition needs maximal performance". No CSV row specifies MTU, chat rate or refusal UI: those come from the four issues. No `guidance/deviation-*.md` touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A joiner on the open Internet gets a working session at 8-16 players, and a stranger cannot crash or flood it.
Today a full snapshot of an 8-player world is several KB, and it reaches a joiner only because the OS IP-fragments it. Some NATs and firewalls drop IP fragments, so that join breaks with no message.
Wire coordinates and speeds are unbounded, so a hostile peer can push integer overflow into the sim.
Chat has no rate limit, and a refused join leaves the player staring at "waiting for the host".
This is the ship gate for an Internet v0 (TARGET: server-authoritative netcode over native UDP).

## Scope

In:
- (a) **Wire range checks.** Every i64 coordinate (points, offsets, lengths) and every i64 velocity that a decoder reads is bounded. Out-of-range input throws like any other malformed input. `k_max_wire_attach_offset_mm` becomes `k_max_wire_coordinate_mm`, and a new `k_max_wire_speed_mm_s` is added. Snapshot version goes 67 to 68, and the kernel hash is updated.
- (b) **Transport fragmentation.** A pure fragment codec (`net/fragment.hpp`). `UdpChannel` fragments every payload over one datagram and reassembles it per peer. This covers snapshots, the Welcome, `k_stats`, game events, inputs and actions, and out-of-band replies. A message over the transport maximum is dropped, but it is counted and logged instead of vanishing silently.
- (c) **Game-event batches.** Live `k_game_events` batches are capped so that each reliable envelope fits one datagram unfragmented.
- (d) **Chat rate limit and backlog.** The pure escalating cooldown, enforced by `GameHost` for joiners, with a private "wait" line on refusal. The client keeps its own copy: it greys the field, shows the remaining time and holds the draft. A joiner whose id is minted after its Hello gets the team lines it missed.
- (e) **Refusal in the client.** The connecting box shows why the host refused the join (server full, kicked), and after a mid-session kick it shows that the host ended the session.
- (f) **Refusal in the browser panel.** A query of a full server answers `full: ...`, and the Play tab greys Connect until a query finds a free slot or the address changes.

Out (do not add):
- Chat mute (stays in issue 26-08-03-06).
- Per-message splitting of `k_stats`, and any change to snapshot cadence or content.
- MTU simulation in `LoopbackLink`, or any change to `WebSocketChannel` (it has no app consumer).
- Saturating or checked adds in the sim (issue 26-09-26-07 (b)); see "Decisions".
- Rate limits on anything but chat; bans, or blocking a kicked client from rejoining.
- A wire protocol version.

## Current state

- **Transport** (`src/unbound/net/udp_channel.{hpp,cpp}`, target `//src/unbound/net:net`):
  - One payload is one `sendto`. The class comment says "MTU fragmentation and large-snapshot chunking are a later concern".
  - The receive buffer is `k_max_datagram = 65536` (in the `.cpp`). A failed `sendto` is silently dropped.
  - Admission: on the server, `setLatchFilter` turns on a per-(address, port) token, an 8-byte LE trailer that the client appends to every outgoing datagram once it has learned the token. A datagram with a bad token is dropped.
  - Byte `0` is the transport-internal challenge tag; `MessageType` (`net/messages.hpp`) runs 1..41.
  - Out-of-band replies (`setQueryResponder`) go straight to the querier through `::sendto`. `k_overview_terrain` is up to 16 KB.
  - Queriers (`serve/config_server.cpp` `queryGameServer`, `queryOutOfBand`) are client-side `UdpChannel`s that call `connectTo`.
- **Sizes today:**
  - An agent record in a snapshot is about 450 B (`putPlayer` in `sync/serialization.cpp`; more with rope pivots), and a projectile about 150 B. A full snapshot is about 3.6 KB at 8 players and 7 KB at 16, and the Welcome adds loadouts.
  - `k_stats`: 107 B per row (issue 26-07-19-04).
  - A `k_game_events` batch holds up to 255 events of 106 B each, about 27 KB, inside one reliable envelope (`GameHost::tick`, `game_host.cpp` around line 1065). The record feed batches the same way (around line 999).
- **Decoders and their bounds:**
  - `sync/serialization.cpp`: `getPoint`, `getLen`, `getSpeed`/`getVel` are unbounded. `checkedAttachOffset` checks against `k_max_wire_attach_offset_mm` (= 2^31, defined in `unbound/state/projectile.hpp`). `getI32Point` and the i32 fields are bounded by their width.
  - `net/messages.cpp`: `decodeActions` reads the origin and aim target through `getPointMm` and the shooter velocity as raw i64, all unbounded.
  - `net/game_events.cpp`: position and attach offset are checked against the same constant; velocity is unbounded.
  - Every decode error is already caught: `GameHost::poll` on the server, and the client loops in `app/session.cpp`.
  - The server judges a client's action origin and velocity in double (`physics/action_gate.cpp` `judgeBasis`).
  - Snapshot version 67; kernel hash `0x97162449253d083b` (`physics/kernel_identity_test.cc`, which hashes the serialized bytes including the version byte).
- **Chat:**
  - `world/chat.hpp` (`//src/unbound/world:chat`): `ChatMessage`, `ChatLine`, `k_max_chat_backlog = 16`, `k_server_chat_agent_id`.
  - Joiners: `GameHost::handleDatagram`'s `k_chat` case (needs `joiner->agent_id`) calls `routeChatOrCommand`. The host ego goes through `postLocalChat`.
  - Private replies: `deliverPrivateChat`.
  - Backlog: `GameHost::onHello` sends `recentChat()`, skipping team lines unless the joiner already has an id that may see them. A joiner's id is minted at its first `k_spawn_request` (`game_host.cpp` around line 585, followed by `assignTeam(pending_team)` and `joinQueue`).
  - Host time: `m_ticks_since_start` (incremented once per `tick()`), tick length `k_physics_tick_ns` (`unbound/kinematics/tuning.hpp`).
  - Client: `app/main.cpp` draws the field (`chat_draft`, `ImGuiInputTextFlags_EnterReturnsTrue` sets `next_panel_actions.chat_send` and clears the draft). `shell/shell.cpp` (around line 442) turns `panel_actions.chat_send` into a `ChatRequest` and closes the field. `shell/routing.hpp` `RoutingState` holds the field state. `FrameInputs::now_ns` is the steady clock.
- **Refusal:**
  - `GameHost::onHello` sends `k_join_refused(k_server_full)` when `max_players > 0 && occupiedSlots() >= max_players`. `kickAgent` sends `k_kicked` three times.
  - `app/session.cpp` `runClientThread` prints and returns, both before the Welcome (around line 2499) and mid-session (around line 3041). The UI never learns: the box freezes at "waiting for the host (N s)".
  - `shell/connect_progress.hpp` (`ConnectProgress`, `connectHintLines`) feeds `app/shell_panels.cpp` `drawConnectingBox`, which `main.cpp` draws only while `AppMode::k_connecting`.
  - `GameHost::serverInfo` sets `player_count = occupiedSlots()`, the same count admission uses. The Play tab (`config_server.cpp` page, `queryServer()` JS) shows the plain-text answer `online: <name>\nmap: <map>\nplayers: N/M\n`. `refreshPlayButtons()` greys the Play buttons until the tutorial is done.
- **Issues:**
  - Closed by this plan: `high-26-09-26-07-attach-offset-position-unchecked`, `low-26-07-19-04-datagram-size-limits`, `low-26-08-04-01-join-refusal-console-only`.
  - Partly closed: `low-26-08-03-06-chat-mute-rate-limit` (it keeps mute).
  - Code links: `game_host.cpp:482` (26-08-04-01), `game_host.cpp:703` (26-08-03-06), `game_events.cpp:172` (26-09-26-07), `messages.hpp:56` (26-07-19-04), `world/chat.hpp:32` (26-08-03-06).
- **Related plan:** `PLAN-vgs-voice-commands` (ready) edits `game_host.*`, `shell/routing.hpp`, `shell/shell.cpp`, `app/main.cpp`, `app/session.cpp` and `net/messages.hpp`, and has its own rate limit with a private "voice lines blocked, wait <n> s" line. This plan's chat wait line uses the same shape.

## Design

### Modules and files

| Part | Files (N = new) | Target / deps |
|---|---|---|
| (a) bounds | `sync/serialization.{hpp,cpp}`, `net/messages.{hpp,cpp}`, `net/game_events.{hpp,cpp}`, `unbound/state/projectile.hpp` (constant removed), `physics/kernel_identity_test.cc` (hash), affected tests | no new deps; drop `//unbound/state:projectile` from `:game_events` only if `unused_deps.py` reports it |
| (b) codec | `net/fragment.{hpp,cpp}` (N), `net/fragment_test.cc` (N) | `//src/unbound/net:fragment` (std only); `:net` deps on it |
| (b) transport | `net/udp_channel.{hpp,cpp}`, `net/udp_channel_test.cc` | `:net` |
| (c) batches | `net/game_events.hpp`, `net/messages.hpp` (`k_reliable_envelope_header_bytes`), `server/game_host.{hpp,cpp}` | `:game_events` deps on `:fragment` |
| (d) chat | `world/chat_rate.{hpp,cpp}` (N), `world/chat_rate_test.cc` (N), `server/game_host.{hpp,cpp}`, `shell/routing.hpp`, `shell/shell.{hpp,cpp}`, `app/main.cpp` | `//src/unbound/world:chat_rate` (std only); deps from `server:game_host`, the shell targets that hold `routing.hpp`/`shell.cpp`, `app:main` |
| (e) refusal | `shell/connect_progress.{hpp,cpp}`, `app/session.cpp`, `app/shell_panels.{hpp,cpp}`, `app/main.cpp` | none new |
| (f) browser | `net/messages.hpp` (`serverFull`), `serve/config_server.{hpp,cpp}` (C++ and page JS) | none new |

Every package edge used already exists (`net -> sync`, `serve -> net`, `server -> world`, `shell -> world`, `app -> *`); `fragment` and `chat_rate` are std-only leaves. No new dependency edge.

### Threads and ownership

There are no new threads. A `UdpChannel` is used by one thread at a time (the server or host thread, or the client net thread), and its assemblers live inside it. `GameHost` chat state lives in `Joiner` on the host thread. The client's cooldown copy lives in `ShellState::routing` on the main thread. The refusal reaches the main thread through the existing `SessionView::connect` publish.

### Decisions (with reasons)

- **Fragment in the transport.** Every message larger than one datagram is covered by one mechanism, and the `Channel` contract ("whole message or nothing") still holds above it. A lost fragment loses the whole message, just as a lost IP fragment does today. That is not a regression, but it now also works through NATs and firewalls that drop IP fragments.
- **No header on small payloads.** A payload of at most `k_max_whole_payload_bytes` whose first byte is not `k_fragment_tag` is sent unchanged, so most traffic (inputs, deltas, acks, chat) carries no overhead. A payload that starts with the tag is always framed, which keeps the codec independent of the protocol.
- **Tag `0xFF`.** `0` is the challenge tag and `MessageType` uses 1..41; a test pins `k_num_messages < 0xFF`.
- **Eviction by count, not time.** `UdpChannel` has no clock. Once `k_max_partial_messages` newer partials exist, an incomplete message is evicted; at the 20 Hz snapshot cadence that takes about 0.2 s. Memory per peer is bounded by `k_max_partial_messages * k_max_fragments * k_fragment_chunk_bytes` (about 300 KB).
- **Message ids start at a random value per channel.** If a server restarts while a client stays connected to the same address, stale partials are unlikely to merge with new fragments.
- **Out-of-band replies are fragmented too.** The 16 KB terrain answer then reaches the browser panel through fragment-dropping paths. Reflection amplification is a follow-up.
- **Oversize means drop, count and log once.** The maximum is 75,840 B (`k_max_message_bytes`), more than the old 65,507 B UDP ceiling, so nothing that fits today stops fitting. The estimated 16-player Welcome with 128 projectiles is about 30 KB, and a test pins that budget.
- **Range checks instead of sim saturation (issue 26-09-26-07 (b), closed by decision).**
  - Every wire-supplied coordinate is bounded by 2^31 mm and every speed by 2^31 mm/s. The sum of two in-range coordinates, or a coordinate plus one tick of travel, is then far inside int64, and the sim's double-to-int rounding stays in range.
  - The kernel and the hash change only through the version byte; sim behaviour is unchanged.
  - The checks sit in each codec's single length, point and speed reader, so new fields inherit them.
- **The constants move to `sync/serialization.hpp`.** They are a codec contract that the net decoders share; `net -> sync` already exists.
- **Snapshot version 67 to 68.** STATUS requires a bump on any decode-range change. The version byte is inside the hashed bytes, so the kernel hash changes in the same commit, and the commit message names the "snapshot decode-range change" (as `kernel_identity_test.cc`'s header comment requires). The replay version stays 2, and old replays are rejected through the stored snapshot version.
- **Live game-event batches fit one datagram (11 events).** Loss then costs one small envelope rather than a 23-fragment one. The record feed keeps `k_max_game_events_per_message`, since a file has no MTU.
- **Chat cooldown:**
  - It is enforced for joiners only. The host's own ego runs the server and could bypass it anyway, and exempting it avoids comparing the shell's wall clock with host ticks (the local time scale).
  - The server judges at host time with `k_chat_server_tolerance_ns`, so jitter between two lines that the client's copy accepted does not make the server refuse the second. A refusal is visible to the sender through the private wait line.
  - Every non-empty `k_chat` counts on both sides, including `/`-commands and whitespace-only lines, so the two copies count the same lines.
  - The cooldown lives in `Joiner`, so a reconnect (a new peer) starts fresh. That is accepted; see follow-ups.
- **Chat backlog.** When `GameHost` first sets a joiner's `agent_id`, after its pending team is applied, the joiner gets the recent team-scope lines that `chatVisibleTo` allows it. Those lines arrive after the all-scope lines it got at Hello, and all-scope lines are not sent again.
- **Refusal UI.**
  - `ConnectProgress` carries a final `refusal`. The connecting box's title and lines change, and `main.cpp` draws the box while connecting or whenever `refusal != k_none` (the mid-session case draws it over the frozen frame).
  - There is no new key: the text tells the player to quit from the menu or close the window, because the client is a process the panel launched and has no lobby to return to.
- **Browser.** A pure `serverInfoText` gives the full answer `full: <name>` as its first line. The JS reads that prefix. `serverFull` states the admission rule once.

### Config, bindings, wire, formats

- **Config:** none. **KEYS.md:** none.
- **Snapshot format:** 68 (layout unchanged, decode ranges tightened). The kernel hash is rewritten. **Replay format:** unchanged.
- **UDP framing:**
  - The fragment datagram is new: `u8 0xFF | u32 message_id LE | u8 index | u8 count | chunk`.
  - Old and new builds do not interoperate: an old peer drops the fragmented Welcome. That is acceptable under the matched-pair rule (PLAN-packaging decisions 5-6); there is still no wire protocol version.
- **Messages:** no new `MessageType`. A server text line, `chat blocked, wait <n> s`, rides `k_chat_line` from `k_server_chat_agent_id`.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_max_datagram_bytes` | 1200 | engineering: QUIC's floor (RFC 9000 §14), inside IPv6 minimum MTU 1280 minus 48 B IPv6+UDP headers | `net/fragment.hpp` |
| `k_transport_trailer_bytes` | 8 | `UdpChannel`'s admission token width (`k_token_bytes` in `udp_channel.cpp`) | `net/fragment.hpp` |
| `k_max_whole_payload_bytes` | 1192 | derived: 1200 - 8 | `net/fragment.hpp` |
| `k_fragment_tag` | `0xFF` | engineering: above every `MessageType`, not the challenge tag 0 | `net/fragment.hpp` |
| `k_fragment_header_bytes` | 7 | derived from the header layout | `net/fragment.hpp` |
| `k_fragment_chunk_bytes` | 1185 | derived: 1192 - 7 | `net/fragment.hpp` |
| `k_max_fragments` | 64 | engineering: max message above the old 65,507 B UDP ceiling | `net/fragment.hpp` |
| `k_max_message_bytes` | 75,840 | derived: 64 x 1185 | `net/fragment.hpp` |
| `k_max_partial_messages` | 4 | engineering: memory bound vs. 20 Hz eviction | `net/fragment.hpp` |
| `k_max_wire_coordinate_mm` | 2^31 | issue 26-09-26-07 (the existing bound, renamed) | `sync/serialization.hpp` |
| `k_max_wire_speed_mm_s` | 2^31 | engineering: over 2000 x the fastest `launch_speed` (833,333 mm/s, `unbound/common/weapon/weapons.hpp`) | `sync/serialization.hpp` |
| `k_snapshot_format_version` | 68 | bump rule (STATUS "Current versions") | `sync/serialization.hpp` |
| `k_reliable_envelope_header_bytes` | 9 | `encodeReliable` layout (type + u64 seq) | `net/messages.hpp` |
| `k_game_events_header_bytes` | 6 | `encodeGameEvents` layout | `net/game_events.hpp` |
| `k_game_event_wire_bytes` | 106 | `encodeGameEvents` layout | `net/game_events.hpp` |
| `k_game_events_per_datagram` | 11 (derived) | (1192 - 9 - 6) / 106 | `net/game_events.hpp` |
| `k_chat_base_cooldown_ns` | 1 s | issue 26-08-03-06 ("starting at 1 s") | `world/chat_rate.hpp` |
| `k_chat_max_cooldown_ns` | 32 s | engineering: five doublings; bounds the state | `world/chat_rate.hpp` |
| `k_chat_server_tolerance_ns` | 250 ms | engineering: covers jitter and one reliable resend at the snapshot cadence | `world/chat_rate.hpp` |

### Public API sketch

```cpp
// src/unbound/net/fragment.hpp  (//src/unbound/net:fragment, std only; namespace unbound)

/// \brief The largest UDP payload the transport puts on the wire, transport trailer included.
/// \detail Inside the IPv6 minimum MTU less the IPv6 and UDP headers, so no datagram the
///   transport sends needs IP fragmentation on a sane path.
inline constexpr std::size_t k_max_datagram_bytes = 1200;
/// \brief Bytes a transport may append after each datagram's payload (UdpChannel's admission token).
inline constexpr std::size_t k_transport_trailer_bytes = 8;
/// \brief The largest payload sent as one datagram.
inline constexpr std::size_t k_max_whole_payload_bytes = k_max_datagram_bytes - k_transport_trailer_bytes;
/// \brief The first byte of every fragment datagram; no MessageType and no transport tag uses it.
inline constexpr std::byte k_fragment_tag{0xFF};
/// \brief Fragment header: u8 k_fragment_tag, u32 message id (little-endian), u8 index, u8 count.
inline constexpr std::size_t k_fragment_header_bytes = 7;
/// \brief The most payload bytes one fragment carries.
inline constexpr std::size_t k_fragment_chunk_bytes = k_max_whole_payload_bytes - k_fragment_header_bytes;
/// \brief The most fragments one message has.
inline constexpr std::size_t k_max_fragments = 64;
/// \brief The largest message fragmentPayload can carry.
inline constexpr std::size_t k_max_message_bytes = k_max_fragments * k_fragment_chunk_bytes;
/// \brief The most incomplete messages one FragmentAssembler holds.
inline constexpr std::size_t k_max_partial_messages = 4;

/// \brief The datagrams that carry `payload` across a datagram link.
/// \detail
///   - `payload.size() > k_max_message_bytes`: empty (nothing is sent; the caller reports the drop).
///   - `payload.size() <= k_max_whole_payload_bytes` and (`payload` empty or `payload[0] !=
///     k_fragment_tag`): one datagram, byte-equal to `payload`.
///   - Otherwise n = ceil(size / k_fragment_chunk_bytes) datagrams (n >= 1). Datagram i is
///     `k_fragment_tag`, `message_id` as u32 little-endian, u8 i, u8 n, then payload bytes
///     [i * k_fragment_chunk_bytes, min(size, (i + 1) * k_fragment_chunk_bytes)); every chunk is
///     non-empty.
///   Every returned datagram is at most k_max_whole_payload_bytes long. Pure.
[[nodiscard]] std::vector<std::vector<std::byte>> fragmentPayload(std::span<std::byte const> payload,
                                                                  std::uint32_t message_id);

/// \brief Reassembles the messages fragmentPayload split, for one sending peer.
class FragmentAssembler {
   public:
    /// \brief Takes one received datagram (any transport trailer already removed); returns the
    ///   message it completes, if any.
    /// \detail
    ///   - Empty, or not starting with k_fragment_tag: a whole message, returned unchanged; no state
    ///     change.
    ///   - A fragment shorter than k_fragment_header_bytes + 1, with count 0 or above
    ///     k_max_fragments, with index >= count, or with a chunk longer than k_fragment_chunk_bytes:
    ///     malformed; nullopt; no state change.
    ///   - A fragment whose message id has a partial with a different count: that partial is
    ///     discarded; nullopt.
    ///   - A fragment whose index its partial already holds: nullopt; no state change.
    ///   - A fragment of an id without a partial starts one; when k_max_partial_messages partials
    ///     are held already, the partial whose first fragment arrived earliest is discarded first.
    ///   - The fragment that gives its partial every index in [0, count) returns the chunks
    ///     concatenated in index order and discards the partial.
    ///   Arrival order is free. A completed id is not remembered: a late duplicate starts a new
    ///   partial that eviction later removes.
    [[nodiscard]] std::optional<std::vector<std::byte>> accept(std::span<std::byte const> datagram);
    /// \brief Incomplete messages held; never above k_max_partial_messages.
    [[nodiscard]] std::size_t partialCount() const;
    /// \brief Discards every partial.
    void clear();
};
```

```cpp
// src/unbound/net/udp_channel.hpp -- class comment: replace the "One datagram per message [...]
// later concern." sentences with:
///   Datagram size: every outgoing payload goes through fragmentPayload (net/fragment.hpp) with a
///   per-channel message id counter that starts at a random value: up to k_max_whole_payload_bytes
///   it is one datagram, unchanged; a larger one travels as fragments. No datagram on the wire
///   exceeds k_max_datagram_bytes, admission token included (the token is appended to EACH
///   fragment, and checked and stripped per datagram before reassembly). receive() passes every
///   datagram from a known peer through that peer's FragmentAssembler and returns only whole
///   messages, so the Channel contract holds for any payload up to k_max_message_bytes, both ways.
///   Out-of-band query replies are fragmented the same way; a connectTo channel reassembles them.
///   A fragment never admits a peer. disconnect() discards the peer's partials. A payload over
///   k_max_message_bytes is not sent (oversizeDrops).

    /// \brief Outgoing payloads (sendTo, broadcast, query replies) not sent because they exceed
    ///   k_max_message_bytes, since construction.
    /// \detail The first such drop also prints one line to stdout, "[net] dropped an outgoing
    ///   message of <n> bytes: over the <k_max_message_bytes>-byte limit"; later drops only count.
    ///   A broadcast counts once, however many peers it targeted.
    [[nodiscard]] std::uint64_t oversizeDrops() const;
```

```cpp
// src/unbound/sync/serialization.hpp

/// \brief The largest magnitude (mm) a decoded i64 length component may have: every point, offset
///   and length deserializeWorldState, deserializeWorldInput, deserializePlayerInput and
///   deserializePlayerControls read, and the points decodeActions (net/messages) and
///   decodeGameEvents (net/game_events) read. A component beyond it throws std::runtime_error;
///   +-k_max_wire_coordinate_mm itself decodes.
/// \detail 2^31 mm, far beyond any map: with every wire coordinate and speed bounded, a sum the sim
///   forms from them (a position plus an attach offset, a position plus one tick of travel) stays
///   far inside int64 and inside the sim's double-to-integer rounding.
inline constexpr std::int64_t k_max_wire_coordinate_mm = std::int64_t{1} << 31;
/// \brief The largest magnitude (mm/s) a decoded i64 velocity component may have, for the same
///   decoders (AgentBody::velocity, ProjectileLive::velocity, an action's shooter_velocity, a game
///   event's velocity). A component beyond it throws std::runtime_error; the bound itself decodes.
inline constexpr std::int64_t k_max_wire_speed_mm_s = std::int64_t{1} << 31;

inline constexpr std::uint8_t k_snapshot_format_version = 68;
// deserializeWorldState's @throws list: replace "a ProjectileLive::attach_offset component whose
//   magnitude exceeds k_max_wire_attach_offset_mm" with "any i64 length component (a point, an
//   attach offset, a deployable half extent) beyond k_max_wire_coordinate_mm, any i64 velocity
//   component beyond k_max_wire_speed_mm_s". deserializeWorldInput, deserializePlayerInput and
//   deserializePlayerControls gain "an aim target or action basis point component beyond
//   k_max_wire_coordinate_mm, an action shooter_velocity component beyond k_max_wire_speed_mm_s".
// unbound/state/projectile.hpp: k_max_wire_attach_offset_mm is deleted.
```

```cpp
// src/unbound/net/messages.hpp

/// \brief Bytes encodeReliable puts before the inner datagram: the k_reliable type byte and u64 seq.
inline constexpr std::size_t k_reliable_envelope_header_bytes = 9;

/// \brief Whether a server answering `info` refuses a new joiner: max_players > 0 and
///   player_count >= max_players (max_players 0 = no limit). The rule GameHost's admission applies.
[[nodiscard]] constexpr bool serverFull(ServerInfoData const& info);

// decodeActions @throws gains: an origin or aim_target component beyond k_max_wire_coordinate_mm, a
//   shooter_velocity component beyond k_max_wire_speed_mm_s.
// The k_stats "\todo ISSUE 26-07-19-04" line is deleted.
```

```cpp
// src/unbound/net/game_events.hpp

/// \brief Bytes before the first event of a k_game_events datagram (type byte, u32
///   map_generation, u8 count).
inline constexpr std::size_t k_game_events_header_bytes = 6;
/// \brief Bytes of one event in a k_game_events datagram (the layout encodeGameEvents documents).
inline constexpr std::size_t k_game_event_wire_bytes = 106;
/// \brief The most events one live k_game_events batch carries: as many as fit, inside a reliable
///   envelope, one unfragmented datagram.
/// \detail encodeReliable(seq, encodeGameEvents(events)) with this many events is at most
///   k_max_whole_payload_bytes; with one more it is not. GameHost sends each joiner's pending events
///   in event order, in batches of at most this many; the record feed keeps batches of up to
///   k_max_game_events_per_message.
inline constexpr std::size_t k_game_events_per_datagram =
    (k_max_whole_payload_bytes - k_reliable_envelope_header_bytes - k_game_events_header_bytes) /
    k_game_event_wire_bytes;
static_assert(k_game_events_per_datagram >= 1);
// encodeGameEvents' doc names k_game_event_wire_bytes instead of the literal "(106 bytes)".
// decodeGameEvents @throws: k_max_wire_attach_offset_mm -> k_max_wire_coordinate_mm, plus a
//   velocity component beyond k_max_wire_speed_mm_s.
```

```cpp
// src/unbound/world/chat_rate.hpp  (//src/unbound/world:chat_rate, std only; namespace unbound)

/// \brief The silence after a sender's first line, and what a lapsed window resets the silence to.
inline constexpr std::int64_t k_chat_base_cooldown_ns = 1'000'000'000;
/// \brief The longest silence doubling reaches.
inline constexpr std::int64_t k_chat_max_cooldown_ns = 32'000'000'000;
/// \brief The slack the server adds when judging a joiner's line (network jitter between two lines
///   the client's own copy accepted).
inline constexpr std::int64_t k_chat_server_tolerance_ns = 250'000'000;

/// \brief One sender's chat rate state: when its last accepted line was judged and the silence that
///   line started.
struct ChatCooldown {
    std::optional<std::int64_t> last_line_ns;           ///< nullopt until a first line is accepted
    std::int64_t cooldown_ns = k_chat_base_cooldown_ns;  ///< the silence after last_line_ns
};

/// \brief How long (ns) until `state` accepts a line at `now_ns`, without tolerance.
/// \detail 0 without a last line; else max(0, *last_line_ns + cooldown_ns - now_ns). Pure.
[[nodiscard]] std::int64_t chatCooldownRemainingNs(ChatCooldown const& state, std::int64_t now_ns);

/// \brief Judges one line at `now_ns` and records it when accepted; returns whether it was.
/// \pre tolerance_ns >= 0.
/// \detail Let C = state.cooldown_ns and e = (now_ns - *last_line_ns, taken as 0 when now_ns is
///   earlier) + tolerance_ns.
///   - No last line: accepted; last_line_ns = now_ns, cooldown_ns = k_chat_base_cooldown_ns.
///   - e < C (the silence): refused; state unchanged.
///   - C <= e < 2C (the window after the silence): accepted; cooldown_ns =
///     min(2C, k_chat_max_cooldown_ns), last_line_ns = now_ns.
///   - e >= 2C (the window lapsed): accepted; cooldown_ns = k_chat_base_cooldown_ns,
///     last_line_ns = now_ns.
[[nodiscard]] bool tryChatLine(ChatCooldown& state, std::int64_t now_ns,
                               std::int64_t tolerance_ns = 0);
```

```cpp
// src/unbound/server/game_host.hpp -- the class comment gains these bullets:
///   - Chat from a joiner (k_chat): a line with empty text is ignored. Otherwise the joiner's own
///     ChatCooldown (world/chat_rate.hpp) judges it with tryChatLine at host time (ticks since
///     start x k_physics_tick_ns) and k_chat_server_tolerance_ns. A refused line is neither stored,
///     routed nor run as a command; the joiner alone gets one private line (deliverPrivateChat)
///     "chat blocked, wait <n> s", n = chatCooldownRemainingNs at that host time rounded up to
///     whole seconds, at least 1. An accepted line takes routeChatOrCommand as before. The host's
///     own ego (postLocalChat) is not rate-limited here. A joiner's cooldown lives as long as its
///     peer slot.
///   - Chat backlog: a Hello gets the recent all-scope lines, plus the team lines a joiner that
///     already has an id may see (chatVisibleTo). When a joiner's agent id is first assigned (after
///     its pending team is applied), it gets the recent k_team lines chatVisibleTo it, oldest
///     first; all-scope lines are not sent again.
///   - Game events go to each joiner in k_game_events batches of at most
///     k_game_events_per_datagram events, in event order.
```

```cpp
// src/unbound/shell/routing.hpp -- RoutingState gains:
    /// \brief The local sender's copy of its chat rate state (world/chat_rate.hpp), judged with
    ///   tolerance 0 at FrameInputs::now_ns; read by the app to grey the chat field.
    ChatCooldown chat_cooldown;

// src/unbound/shell/shell.hpp -- stepShell's \detail, the chat-send sentence becomes:
///      a non-empty chat send that tryChatLine(routing.chat_cooldown, now_ns) accepts issues its
///      ChatRequest in the field's scope and closes the field; a non-empty one it refuses issues
///      nothing and leaves the field open; an empty one issues nothing and closes the field.
```

```cpp
// src/unbound/shell/connect_progress.hpp

/// \brief Why the host ended a connect attempt or a session; final once set.
enum class ConnectRefusal : std::uint8_t { k_none, k_server_full, k_kicked };

struct ConnectProgress {
    bool connected = false;
    std::uint32_t hellos_sent = 0;
    double seconds_waiting = 0.0;
    /// \brief Set when the host's k_join_refused ended the attempt (connected false) or the session
    ///   (connected true); the client thread has stopped.
    ConnectRefusal refusal = ConnectRefusal::k_none;
};

/// \brief The connecting box's title line.
/// \detail refusal k_none: "Connecting to <host>:<port> ...". Otherwise "<host>:<port> refused the
///   join" when not connected, "<host>:<port> ended the session" when connected. Pure.
[[nodiscard]] std::string connectBoxTitle(ConnectProgress const& progress, std::string const& host,
                                          std::uint16_t port);

/// \brief The lines the connecting box shows under its title.
/// \detail refusal other than k_none: exactly two lines whatever the other fields hold: "the server
///   is full" (k_server_full) or "you were kicked" (k_kicked), then "quit from the menu or close
///   the window". refusal k_none: unchanged -- connected: empty; seconds_waiting < 5.0: one line,
///   "waiting for the host (N s)"; otherwise that line plus the four checklist lines (host running
///   and on the same release; UDP port <port> forwarded on the host's router; host firewall allows
///   unbound; you are not connecting to your own public address from inside your own network);
///   N = floor(seconds_waiting). Pure.
/// \pre progress.seconds_waiting >= 0.
[[nodiscard]] std::vector<std::string> connectHintLines(ConnectProgress const& progress,
                                                        std::uint16_t port);

// app/shell_panels.hpp drawConnectingBox: draws connectBoxTitle then connectHintLines; main.cpp
//   calls it while app_mode == k_connecting OR view->connect.refusal != k_none.
```

```cpp
// src/unbound/serve/config_server.hpp

/// \brief The Play tab's answer to a server query: three lines, each ending in '\n':
///   "full: <server_name>" when serverFull(info), else "online: <server_name>"; then
///   "map: <map_name>"; then "players: <player_count>/<max_players>" (decimal). Pure.
[[nodiscard]] std::string serverInfoText(ServerInfoData const& info);
```

### Behaviour not in a header (reviewer and playtest check these)

- **`app/session.cpp`.**
  - Both `k_join_refused` paths set `connect_progress.refusal` from the reason (`k_server_full` to `k_server_full`, `k_kicked` to `k_kicked`), keep the existing `[net]` print, publish the session view once with it, and then return.
  - The mid-session path uses the same `ConnectProgress` with `connected = true`.
- **`app/main.cpp` chat field.**
  - Compute `remaining = chatCooldownRemainingNs(shell.routing.chat_cooldown, <this frame's FrameInputs::now_ns>)`.
  - When `remaining == 0`, the prefix is `all:`/`team:` as today.
  - When `remaining > 0`:
    - the prefix is `all (wait N s):`/`team (wait N s):`, with N = ceil(remaining / 1 s);
    - the prefix and the input are drawn in `ImGuiCol_TextDisabled`;
    - the field stays typeable;
    - Enter sets no `chat_send` and keeps the draft.
- **Browser page JS** (in `config_server.cpp`'s page).
  - `queryServer()` sets `serverFullLock = text.startsWith('full:')` and calls `refreshPlayButtons()`.
  - `refreshPlayButtons()` disables `btn-play-connect` when the tutorial lock or `serverFullLock` holds. It also shows a new `<p class="dim" id="play-full-note">` reading "server full: Connect is off until a query finds a free slot" while `serverFullLock` holds.
  - An `input` event on `play-address` clears `serverFullLock` and calls `refreshPlayButtons()`.
  - `queryGameServer` returns `serverInfoText(info)`.
- **`UdpChannel` internals.**
  - Each `Peer` owns a `FragmentAssembler`.
  - A move must carry the assemblers, the message id counter, the drop counter and the logged flag.
  - The token challenge reply (tag 0) is unchanged and never fragmented.

## Acceptance criteria

1. `fragmentPayload` and `FragmentAssembler` behave as their Doxygen states, for every input class listed in the test contract.
2. Over real UDP sockets, any payload of 0..`k_max_message_bytes` bytes arrives as one byte-equal `Datagram` in both directions: client `send` to server, server `sendTo` and `broadcast` to clients. This holds with the admission token on.
3. An out-of-band responder reply of more than `k_max_whole_payload_bytes` reaches a `connectTo` querier intact.
4. No datagram any `UdpChannel` puts on the wire exceeds `k_max_datagram_bytes`.
5. A payload over `k_max_message_bytes` is not delivered, increments `oversizeDrops()` by one, and the first such drop prints the documented line.
6. A fragment from an unknown address never admits a peer, with or without the latch filter on; a fragment with a bad token is dropped like any other datagram.
7. A `k_full | k_loadouts` Welcome is at most `k_max_message_bytes`. The world for this check: 16 agents, each with `grapple.pivot_count == k_rope_max_pivots`, and 128 projectiles.
8. For every decoder named in the `k_max_wire_coordinate_mm` / `k_max_wire_speed_mm_s` Doxygen, a component at plus or minus the bound decodes and one beyond it throws `std::runtime_error`.
9. `k_max_wire_attach_offset_mm` exists nowhere in the tree. `k_snapshot_format_version` is 68, and `kernel_identity_test` passes with the updated hash, committed with a message naming the snapshot decode-range change.
10. Every live `k_game_events` batch a joiner receives holds at most `k_game_events_per_datagram` events, and all events of a tick arrive in order. The record feed's batching is unchanged.
11. `tryChatLine` and `chatCooldownRemainingNs` follow their Doxygen.
12. A joiner's second line inside its cooldown is not delivered to anyone and is not run as a command, and that joiner receives exactly one private line starting with `chat blocked, wait `. The same joiner's line after the cooldown is routed. The host ego's lines are never limited by `GameHost`. Empty text is ignored without counting.
13. A joiner that Hellos before it has an id, picks a team and spawns receives every recent team line of that team (and of every team, as a spectator) after its spawn, and no all-scope line twice.
14. A chat send that `stepShell` refuses issues no `ChatRequest` and leaves `routing.chat_input_open` true. In-game, the field greys and shows the wait at 1280x720 and 1920x1080.
15. A refused join shows the refusal title and the two lines instead of "waiting for the host", for `k_server_full` and for `k_kicked`. A mid-session kick shows "ended the session" over the frozen frame. The box is centred and readable at 1280x720 and 1920x1080.
16. The Play tab's query of a full server shows `full: <name>` and greys Connect with the note. A non-full answer or an address edit re-enables Connect, subject to the tutorial lock.
17. Issues `high-26-09-26-07-*`, `low-26-07-19-04-*` and `low-26-08-04-01-*` are deleted with every code link. `low-26-08-03-06-*` is rewritten to the mute item alone (title "Chat mute"), the link in `world/chat.hpp` is retitled to match, and the `game_host.cpp` link is removed.
18. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests use the constants by name, never their literal values.

- **`fragmentPayload`** (`net/fragment_test.cc`):
  - Classes: empty payload; 1 byte not tag; exactly `k_max_whole_payload_bytes` not starting with the tag; `k_max_whole_payload_bytes + 1`; a 1-byte payload `{k_fragment_tag}`; a tag-first payload of `k_max_whole_payload_bytes`; exactly `k_max_message_bytes`; `k_max_message_bytes + 1`.
  - Assert, per class: the datagram count (1 and byte-equal for the whole classes; ceil(size / chunk) otherwise; `k_max_fragments` at the maximum; empty above it); the header fields of every fragment (tag, LE id, index, count); every datagram <= `k_max_whole_payload_bytes`; the concatenated chunks equal the payload.
- **`FragmentAssembler::accept`:**
  - A whole datagram (including empty) passes through unchanged with `partialCount()` unchanged.
  - In-order and reversed or shuffled delivery of a multi-fragment message returns it once, on the last fragment, with `partialCount()` back to 0.
  - Round trip: for every `fragmentPayload` class above, feeding the datagrams returns the payload.
  - A duplicate fragment gives nullopt and no change.
  - Malformed cases (header only with no chunk, count 0, count `k_max_fragments + 1`, index == count, chunk `k_fragment_chunk_bytes + 1`) give nullopt and no change.
  - Count mismatch on a held id: nullopt, and `partialCount()` drops by one.
  - Eviction: starting `k_max_partial_messages + 1` incomplete ids keeps `partialCount() == k_max_partial_messages`. Completing the first id afterwards yields nothing, while the newest still completes.
  - `clear()` empties.
- **Tag relation** (`net/messages_test.cc`, add the `:fragment` dep): `toUnderlying(MessageType::k_num_messages) <= std::to_integer<std::uint8_t>(k_fragment_tag)` and `k_fragment_tag != std::byte{0}`.
- **`UdpChannel`** (`net/udp_channel_test.cc`, real loopback sockets as the file already does):
  - A server with `setLatchFilter`, and a client that completes the token handshake with a small Hello.
  - Sizes 0, `k_max_whole_payload_bytes`, `k_max_whole_payload_bytes + 1`, about 10 KB, and `k_max_message_bytes`, both directions plus `broadcast` to two clients: each arrives once, byte-equal.
  - `k_max_message_bytes + 1`: nothing arrives, and `oversizeDrops()` goes 0 to 1 (then 2 on a second).
  - A query responder returning about 16 KB reaches a `connectTo` channel whole.
  - A raw `platform` socket acting as a peer sees no datagram above `k_max_datagram_bytes`.
  - Raw fragment datagrams from an unadmitted socket produce no peer (`peerCount()` unchanged).
  - Do not test the log text, the id counter, or timing.
- **Welcome budget** (`net/messages_test.cc`): acceptance criterion 7's world; `encodeWelcome(...).size() <= k_max_message_bytes`.
- **Range checks:**
  - `sync/serialization_test.cc`: for an agent `body.position` component, a projectile `velocity` component, an `attach_offset` component, a deployable half extent, a controls `aim_target`, and an action basis origin and shooter velocity in a `WorldInput`, plus-or-minus the bound decodes and plus-or-minus (bound + 1) throws. Forge the value by serializing a state that holds it.
  - `net/messages_test.cc` `decodeActions`: origin, aim_target and shooter_velocity, same classes.
  - `net/game_events_test.cc`: position, velocity and attach_offset, same classes.
  - Existing tests that name `k_max_wire_attach_offset_mm` switch to `k_max_wire_coordinate_mm`.
  - Do not assert the version number's value.
- **Game-event batches:**
  - `net/game_events_test.cc`: `encodeReliable(1, encodeGameEvents(n events)).size()` is <= `k_max_whole_payload_bytes` for n = `k_game_events_per_datagram` and > it for n + 1.
  - `server/game_host_test.cc` (LoopbackLink, as the file does): a tick that produces more than `k_game_events_per_datagram` events. Several agents firing, or a multi-pellet weapon, both work. Every decoded `k_game_events` batch to the joiner has at most `k_game_events_per_datagram` events, and the concatenation equals the tick's events in order.
- **`tryChatLine` / `chatCooldownRemainingNs`** (`world/chat_rate_test.cc`):
  - The first line is accepted.
  - At `last + C - 1`: refused, state unchanged.
  - At `last + C`: accepted, C doubled.
  - At `last + 2C - 1` after a line: doubles. At `last + 2C`: resets to base.
  - Tolerance t: accepted at `last + C - t`, refused at `last + C - t - 1`.
  - Repeated window sends never push `cooldown_ns` above `k_chat_max_cooldown_ns`, and stay at it.
  - `now` before `last`: refused.
  - Remaining: 0 initially; `C` right after an accept; 0 at and after `last + C`.
  - Do not test with a negative tolerance.
- **`GameHost` chat** (`server/game_host_test.cc`):
  - A joiner with an id sends two `k_chat` lines in the same tick. The host's local chat and a second joiner see only the first. The sender receives one `k_chat_line` from `k_server_chat_agent_id` whose text starts with `chat blocked, wait `.
  - After `k_chat_base_cooldown_ns` worth of ticks, a third line is routed.
  - Two `postLocalChat` lines in one tick are both delivered.
  - A `k_chat` with empty text followed by a real line in the same tick: the real line is routed.
  - A `/`-command inside the cooldown is not executed (for example `/restart` leaves the world untouched).
- **Backlog** (`server/game_host_test.cc`):
  - Before joiner B connects, a team-1 member posts one all-line and one team-1 line.
  - B Hellos (gets only the all-line), requests team 1 and spawns: it then gets the team line, and the all-line was received exactly once.
  - The same flow on team 2: no team-1 line.
- **`stepShell` chat gate** (`shell` tests):
  - Open the field, `panel_actions.chat_send = "a"` at `now_ns` T: one `ChatRequest`, field closed.
  - Reopen, send "b" at T + 1 ms: no request, field open.
  - Send at T + `k_chat_base_cooldown_ns`: a request.
  - An empty send closes the field without a request.
- **`connectBoxTitle` / `connectHintLines`:**
  - Each refusal value crossed with connected/not connected gives the title and exactly the two lines. Refusal lines ignore `seconds_waiting`.
  - `k_none` keeps the existing classes (connected empty; under 5 s one line; 5 s and over five lines, port in the second).
- **`serverFull` / `serverInfoText`:**
  - `max_players` 0 with any count: not full.
  - count `max - 1`: not full. count `== max`: full. count `> max`: full.
  - The text's three lines and the `full:`/`online:` prefix follow `serverFull`.
- **Smoke scenario** (`net/udp_session_test.cc`, extend):
  - A `GameHost` on a `UdpChannel` with 15 bots and one client over a real `UdpChannel` running the app's join order (Hello, Welcome, spawn request).
  - The client decodes a Welcome whose encoded size exceeds `k_max_whole_payload_bytes`, keeps applying snapshots for 200 host ticks, and the host channel's `oversizeDrops()` stays 0.
  - The client then sends three chat lines in one tick: the first is routed, and each of the other two draws one private wait line.
- **Must not be tested:** the literal values of any constant in the Numbers table; the message id counter; eviction timing; the kernel hash value; ImGui drawing; log line text other than as documented.

## Playtest steps

The orchestrator assigns `P-NET-<NN>` numbers. All steps use two machines on different networks, unless a step says otherwise.

1. **Internet join at 16 agents.**
   - Setup: on the host, server config `bots = 15`, `max_players = 16`, `upnp = 1`; run `./play --host` on a home connection behind NAT. The friend runs `./play --connect <host public IP>`. Play 10 minutes of mixed combat.
   - Correct: the join completes within a few seconds; bots move smoothly; the host terminal never prints `[net] dropped an outgoing message`.
   - Wrong: the joiner hangs at "waiting for the host", or the world freezes or stutters every few seconds.
   - Then re-run P-NET-01 and P-NET-10 on this link.
2. **Server full.**
   - Setup: host with `max_players = 1` (the host's own player fills it). Friend connects.
   - Correct: the box reads "<ip>:<port> refused the join", then "the server is full" and "quit from the menu or close the window", at 1280x720 and 1920x1080.
   - In `--configure`, Play tab: query the host's address. Correct: the first line reads `full: <name>`, Connect is greyed and the note shows. Editing the address re-enables Connect.
   - Raise `max_players` to 2, restart, query again. Correct: `online:`, Connect enabled.
   - Wrong: a frozen "waiting for the host (N s)", or Connect clickable on a full answer.
   - Over-corrected: Connect greyed after an `online:` answer.
3. **Kick.**
   - Setup: the joiner is in game; the host types `/kick <joiner name>`.
   - Correct: the joiner sees "<ip>:<port> ended the session / you were kicked" over the frozen frame, and the menu still opens and quits.
4. **Chat cooldown (joiner).**
   - Press Y, send "1". Reopen at once: the prefix reads `all (wait 1 s):` greyed, and Enter keeps the text. After the countdown, Enter sends.
   - Send again within the next second: the next wait shows 2 s.
   - Wait more than twice the shown wait: back to 1 s.
   - Wrong: lines go out back to back.
   - Over-corrected: a line sent right after the countdown ends draws "chat blocked, wait 1 s" from the server more than rarely, or the field cannot be typed into while greyed.
5. **Team backlog.**
   - Setup: host on team 1 (tdm) sends a team line. A friend connects, picks team 1 and spawns.
   - Correct: the friend sees the team line after spawning.
   - Repeat with the friend on team 2. Correct: the friend never sees it.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and the three merge-gate scripts on its own.

1. **Wire bounds (a).**
   - Move and rename the constant into `sync/serialization.hpp`, add the speed bound, and delete the `projectile.hpp` constant.
   - Route `getPoint`, `getLen` and `checkedAttachOffset` through one checked length reader, and `getSpeed` through a checked speed reader (`serialization.cpp`).
   - Checks in `messages.cpp` (`getPointMm` for every user, shooter velocity) and `game_events.cpp` (position, velocity, attach offset).
   - Doxygen as sketched; tests renamed and extended.
   - Version 68; run `bazel test //src/unbound/physics:kernel_identity_test`, copy the reported hash into `k_kernel_identity_hash`, and commit with a message naming the snapshot decode-range change.
   - Delete issue 26-09-26-07 and the `game_events.cpp` link.
2. **Fragment codec (b).** `//src/unbound/net:fragment` plus `fragment_test`; the tag relation test in `messages_test`. No users yet.
3. **Transport (b).**
   - `UdpChannel` send paths (`sendTo`, `broadcast`, query replies), receive reassembly, `disconnect`, moves, `oversizeDrops`, and the class comment.
   - `udp_channel_test` cases, the Welcome budget test, and the smoke test in `udp_session_test`.
4. **Event batches (c).**
   - `k_reliable_envelope_header_bytes`, the `game_events.hpp` constants (`:game_events` gains `:fragment`), and `GameHost`'s live batching plus its class-comment bullet; tests.
   - Delete issue 26-07-19-04 and the `messages.hpp` link. The orchestrator strikes PLAN-ship-v0 row 10.
5. **Refusal (e, f).**
   - `ConnectRefusal`, `connectBoxTitle` and the `connectHintLines` change with tests.
   - `session.cpp` publishing; `drawConnectingBox` and the `main.cpp` condition.
   - `serverFull`, `serverInfoText` and the page JS, with tests.
   - Delete issue 26-08-04-01 and the `game_host.cpp:482` link.
6. **Chat (d).**
   - `//src/unbound/world:chat_rate` plus tests.
   - `Joiner::chat_cooldown`, enforcement and the wait line in the `k_chat` case, the backlog at first id assignment, and the class-comment bullets, with tests.
   - `RoutingState::chat_cooldown`, the `stepShell` gate and its Doxygen, with tests; the `main.cpp` field.
   - Rewrite issue 26-08-03-06 to mute only, retitle the `world/chat.hpp` link, and remove the `game_host.cpp:703` link.

Parallel work:
- Do not run this plan in parallel with PLAN-vgs-voice-commands. Both edit `server/game_host.*`, `shell/routing.hpp`, `shell/shell.*`, `app/main.cpp`, `app/session.cpp` and `net/messages.hpp`. Either order works, and the second one rebases.
- Do not run it in parallel with any plan that changes `sync/serialization.*` or the kernel hash.
- Steps 1-4 touch neither `app/` nor `shell/`. A plan limited to audio, render or the scene viewer (FIX2's audio side, FIX4) can run beside it if the orchestrator checks that file sets are disjoint.

## Open questions

None.

## Out of scope / follow-ups

- **Chat mute:** issue 26-08-03-06, which stays open.
- **Out-of-band reflection amplification.** A 1-byte, spoofable `k_overview_terrain_request` makes the server send about 16 KB to the claimed source, and this plan only changes how those bytes are framed. Fixes: answer queries only after a token round trip, or cap reply sizes. File as an issue (netcode, high once v0 is public).
- **Reconnect resets the chat cooldown.** A peer that reconnects gets a fresh cooldown, about one extra line per reconnect. Keying the cooldown by `player_uid` would fix it.
- **Loss amplification of large fulls.** A 9-fragment full snapshot survives 5 % loss about 63 % of the time. Deltas keep play going, but sending fulls less often or splitting them would help at high loss.
- **`LoopbackLink` with an MTU and fragment loss,** so the headless session tests see fragmentation too.
- **`k_stats` split per row,** for loss resilience at 64 players.
- **Issue 26-09-26-07 (b)** is closed by decision (bounded inputs). Revisit if a non-wire source of extreme positions appears (map data, tools).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time). The sim is untouched; only decode ranges and the version byte change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
