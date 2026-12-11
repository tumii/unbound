# PLAN-wire-transport-b: a connection nonce, a stream epoch per Hello, and a leave message

Status: ready
Pair: high (the Hello, the Welcome and the reliable restart run across two threads' state machines on the host and the client; a wrong epoch rule loses every reliable message of a reconnect or a map change until the 5 s release)
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §2 row `wire-bump` (transport half) and §3 S8 ("coasting ghost body: no (the leave message and the Hello-only timeout cover it)"); docs/reports/2026-12-10-netcode-16v16-audit.md findings #23 (no stream epoch: stale envelopes take the place of new ones after a Hello reset) and #11 (no leave message: a quitter's body stays shootable for 5 s and its slot stays taken).
Concept sources: none in guidance/ (transport). No deviation or under-playtest file applies.
Depends on: `PLAN-wire-transport-a.md` merged (bundles carry an epoch; `ReliableStream(config, epoch)`, `reset(epoch)`, `epoch()`, foreign bundles dropped). Next: `PLAN-wire-transport-c.md`, then `-d.md`. Series order: timing-visibility-a, timing-visibility-b, wire-snapshot-a (any time before wire-snapshot-b), wire-transport-a, -b (this part), -c, -d, wire-snapshot-b, actions-in-inputs-a, -b, -c, wire-renumber, lead-shedding. One plan builds at a time.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After an outage or a map-wait re-Hello both ends restart their reliable streams at seq 1, but nothing tells the old stream's envelopes from the new one's: a stale Welcome can reset the client's stream before the host has reset its own, and old envelopes with high seqs then sit in the gap buffer and are delivered later in the wrong place (issue 26-11-04-15 (b)). Every Hello episode now carries a nonce; the host's stream for that connection takes it as its epoch and echoes it in every Welcome; each end drops bundles of another epoch, and the client adopts only a Welcome that answers its newest Hello. The same epoch lets a quitting client tell the host "I am gone" in a datagram the host can match to the live connection: the body and the slot go at once instead of after 5 s.

## Scope

- In:
  - Hello `u8 type | u8 year | u8 week | u8 letter | u32 nonce` (the version handshake bytes 0..3 unchanged); `decodeHelloNonce`.
  - Welcome gains `u32 stream_epoch` after the map generation; `decodeWelcomeStreamEpoch`. The Welcome's documented one-datagram bound drops from 6 flags to 5 (Design, "Welcome size").
  - New `MessageType::k_leave = 48`, `encodeLeave` / `decodeLeave`.
  - `GameHost`: a Hello's nonce becomes the joiner's stream epoch; a repeated Hello with the current epoch keeps the stream; every Welcome carries the epoch; a matching `k_leave` releases the joiner at once.
  - `session/joiner_link`: `hello_nonce`, `stream_epoch`, Hello episodes, the epoch rule of `adoptWelcome`, `welcomeRestartsStream`, `leaveEpochs`, `k_leave_repeats`.
  - `client_session.cpp`: episodes at the handshake, an outage and a map wait; the Welcome gate; the stream built and reset with the adopted epoch; the leave on exit.
  - Stress client: nonce in its Hello, its stream reset to the epoch of its first Welcome.
- Out (non-goals and follow-ups):
  - Authenticating raw server control datagrams with the epoch (issue 26-12-11-69 stays open, out of this series; the epoch is the natural key for it).
  - A server-to-client "server closing" message; the stress client sending a leave.
  - Kill credit for the last damager of a player who leaves: a new scoring rule, non-goal. A leave removes the body and frees the slot at once, exactly as the 5 s timeout release does today; a body that coasts or stays after a leave was declined (feels-local report §3, S8: "coasting ghost body: no").
  - Restating a refused map-change Welcome (issue 26-12-11-06 stays open).
  - Any change to `awaitsReliableRestart`, `acceptsUnauthenticatedControl`, the drain suppression or the 3 s / 1 s / 500 ms client timers.

## Current state

- `src/unbound/net/messages.hpp:320-331`: the Hello is `u8 type | u8 year | u8 week | u8 letter`, "layout fixed for good"; `decodeHelloVersion` ignores bytes after byte 3. `:332-343` Welcome = type, `u64 agent_id`, `u32 map_generation`, then the reduced world; its Doxygen (`:339-340`) promises one datagram "for any world with at most 6 flags", pinned by `messages_test.cc:225-232` `WelcomeOfACrowdedWorldIsOneDatagramUpToSixFlags` (`encodeWelcome(64, makeCrowdedWorld(n), 1)` for n in {0, 2, 6} at most `k_max_whole_payload_bytes` = 1192, `net/fragment.hpp:21`). A payload over 1192 B is still delivered: `UdpChannel` fragments it (`udp_channel.cpp:239`). `:47-99` `MessageType` ends at `k_poll_action = 47`, `k_num_messages`.
- `src/unbound/server/game_host.cpp:1596-1609`: a Hello whose version differs is refused (`k_version_mismatch`); otherwise `onHello(peer)`. `:1354-1416` `onHello`: admission for an unknown peer (`fresh.reliable = ReliableStream{hostJoinerStreamConfig()}`, `:1368`); a known peer's repeat within `k_hello_repeat_min_ticks` (25, `game_host.hpp:115`) is ignored (`:1372-1375`); otherwise everything per joiner is reset (`:1380-1394`: acks, `acked_at_produced`, `sent`, `events_from`, `reliable.reset()`, owed team and summaries, `refusals_at_restate`, `last_poll`, `snapshots_sent`, `is_admin`, `queueAllLoadouts`), and session info, Welcome, match state, sim rules, roster, spawn markers go out raw, recent chat on the stream (`:1395-1415`). Welcomes are encoded at `:324`, `:370`, `:1040`, `:1401`, `:1457`, `:1474`, `:1487`, `:1519`. `:1908-1923` `releaseJoinerByPeer` ("as if timed out": `k_player_left` on the next `tick()`, roster dirty). `:2097-2118` the timeout release after `k_client_timeout_ticks` (500).
- `src/unbound/session/joiner_link.hpp:24-31` `JoinerLink` {map_generation, last_welcome_ns, local_id, connection_lost, awaiting_map_welcome, map_wait_hello_sent}; `:33-38` `WelcomeFacts`; `:51-74` `adoptWelcome` (stale only for a same-generation, not-newer tick outside an outage or map wait); `joiner_link.cpp:9-28` rebuilds the whole link on adoption. `:140` `awaitsReliableRestart` = `connection_lost || map_wait_hello_sent`; `:153` `acceptsUnauthenticatedControl` the same.
- `src/unbound/session/client_session.cpp:221` `JoinerLink joiner_link`; `:352-417` the handshake: Hellos every 500 ms (`:398-401`), the first raw Welcome builds the client (`:356-375`), no reliable unwrap before it; `:484` `ReliableStream reliable{joinedClientReliableConfig()}`; `:646-668` the receive loop: while `reliable_restart_pending` raw `k_reliable` is skipped and a raw `k_welcome` resets the stream; `:676-` dispatch, `adoptWelcome` at `:680-683`; `:1086-1095` the map-wait re-Hello every 500 ms sets `map_wait_hello_sent` (`:1091-1093`); `:1103-1106` `connection_lost` after 3 s of silence (`:1105`); `:1117-1124` outage Hellos every 1 s (`:1123`); the thread ends when `stop_token` is requested (the loop at `:627`); the handshake loop (`:353`) returns at `:417` when stopped.
- `tests/stress/stress_client.cpp:340` `sendHello()` = `encodeHello()`; `:128`, `:146-149` Hellos while connecting; `:357-372` every raw datagram unwrapped on `m_reliable`; `:366-382` `adoptWelcome`.
- Client-to-server datagrams carry `UdpChannel`'s address-bound token (`src/unbound/net/udp_channel.hpp:49-66`), so a forged leave from another address is dropped by the transport.
- `docs/issues/low-26-11-04-15-loadout-cache-seam-and-reconnect-order.md` item (b): this part closes it; items (a) and (c) stay. Code link `tests/stress/stress_client.hpp:164` names the issue for (a), stays.
- STATUS: `docs/status/network.md` lines 13 (Hello, joiner), 19 (version handshake).

## Design

Modules: `net` (`messages.{hpp,cpp}`), `server` (`game_host.{hpp,cpp}`), `session` (`joiner_link.{hpp,cpp}`, `client_session.cpp`), `tests/stress` (`stress_client.{hpp,cpp}`). No new BUILD edge (`joiner_link` already depends on `:messages` and `:reliable_stream`).

### Wire

- Hello: `u8 type | u8 year | u8 week | u8 letter | u32 nonce LE` (8 bytes). Bytes 0..3 keep the handshake layout, so a build of any version still reads the version and refuses with a reason.
- Welcome: `u8 type | u64 agent_id | u32 map_generation | u32 stream_epoch | world`.
- `k_leave = 48` (client -> server, plain): `u8 type | u32 stream_epoch LE`. Bytes after it are ignored.

### Welcome size

Every Welcome field is fixed width, so its size follows from the layout (`sync/serialization.cpp` `snapshotRecords`, `putPlayer`, `putFlag`; `sync/snapshot_records.cpp` `joinSnapshotRecords`): 1 type + 8 agent id + 4 generation + the world. The world is the head 78 B (magic 4, version 1, sections 1, tick 8, `next_deployable_id` 8, `flag_return_ns` 8, slice 48), six section counts 24 B, the recipient's owner-form record with loadout 471 B (form 1, ids 16, suit and team 2, loadout 6, body 112, vitals 30, slots 112, arm 27, grapple 59 + 2 pivots x 33, melee 22, look 18), and 100 B per flag (`putFlag`: 2 + 3 x 24 + 8 + 8 + 4 + 6). So today's crowded Welcome is 586 + 100 n bytes: 1186 B at 6 flags, 6 B under 1192.

The epoch adds 4 B (1190 at 6 flags), and `PLAN-actions-in-inputs-a.md` adds the Welcome's `action_seq_floor` varint, up to 10 B, which its relation test pins at floor 2^64 - 1: 1200 B at 6 flags, over the datagram. So this part lowers the documented bound to 5 flags: 1090 B after this part (102 B margin), 1100 B after actions-in-inputs-a (92 B margin). The 5-flag bound holds whatever the agent record's exact size: a flag record is a fixed 100 B and today's 6-flag relation passes, so the 5-flag Welcome has at least 100 B of margin today, of which the two fields take 14. Five flags cover every flag layout a map offers (one team-0 flag, or one flag per team 1 and 2: `world/map_flag_modes.hpp:10-14`), and a larger Welcome is still delivered as fragments.

### Host

- A Hello whose version matches but which carries no nonce is ignored (no answer, no joiner); only a broken client sends one.
- Unknown peer: admission as today; the new joiner's stream is constructed with epoch = nonce.
- Known peer, inside `k_hello_repeat_min_ticks` of its last answered Hello: ignored, as today.
- Known peer, nonce equal to its stream's `epoch()` (a repeat of the current connection's Hello, its Welcome lost): `last_hello_tick` set; delta baselines reset as today (`last_acked_ns`, `acked_at_produced`, `sent`, `snapshots_sent`); session info, Welcome, match state, sim rules, roster and spawn markers sent raw as today. The stream and everything queued for it stay: `reliable`, `events_from`, the owed team, summaries and loadouts, `refusals_at_restate`, `last_poll`, `is_admin`; no chat replay and no loadout set is queued.
- Known peer, another nonce: today's full reset with `reliable.reset(nonce)`.
- Every Welcome the host sends to a joiner carries that joiner's `reliable.epoch()`.
- `k_leave` from an admitted joiner whose decoded epoch equals its `reliable.epoch()`: after the datagram's switch, "[host] peer <peer> left" is printed and the joiner is released by `releaseJoinerByPeer` (body removed through `GameServer::removeAgent` exactly as a timeout release, `k_player_left` on the next `tick()`, roster dirty). Another epoch, or an unadmitted sender: ignored. A leave credits no kill to anyone (non-goal above).

### Client (`JoinerLink`)

- New fields `hello_nonce` (the newest Hello episode's nonce) and `stream_epoch` (the epoch of the host stream the client holds: the nonce of the Hello whose Welcome it adopted, 0 before any).
- An episode begins at the handshake, when an outage is declared, and at the first re-Hello of a map wait; every Hello of an episode carries the same nonce, so the host restarts its stream once per episode. `beginHelloEpisode` steps `hello_nonce` by one, skipping `stream_epoch`, so a client awaiting an answer always has `hello_nonce != stream_epoch` (`awaitsHelloAnswer`). The session seeds `hello_nonce` once per thread from `std::random_device` before the first episode, so two processes on one address do not share epochs.
- A Welcome's epoch must be `hello_nonce` while `awaitsHelloAnswer`, else `stream_epoch`; any other Welcome is stale (`adoptWelcome` returns nullopt). Adoption sets `stream_epoch` to the Welcome's epoch and keeps `hello_nonce`.
- The receive loop (`client_session.cpp:646-668`): while `reliable_restart_pending` (unchanged: `awaitsReliableRestart`), raw bundles are skipped as today; a raw Welcome resets the stream only when `welcomeRestartsStream(joiner_link, epoch)`, with `reliable.reset(epoch)`. A stale pre-Hello Welcome therefore resets nothing (issue 26-11-04-15 (b)). Outside a restart, the stream itself drops bundles of another epoch (part a).
- The handshake (`:356-375`) adopts only a Welcome for which `welcomeRestartsStream` holds, and sets `joiner_link.stream_epoch`; `reliable` is constructed with `joiner_link.stream_epoch` (`:484`).
- Outage: `declareConnectionLost` replaces `connection_lost = true` (`:1105`); map wait: `noteMapWaitHello` replaces `map_wait_hello_sent = true` (`:1093`); every Hello sends `encodeHello(k_game_version, joiner_link.hello_nonce)`.
- Leave: when the thread ends by `stop_token` (after the main loop, and in the handshake's stopped return after at least one Hello went out), it sends `k_leave_repeats` copies of `encodeLeave(e)` for every `e` in `leaveEpochs(joiner_link)`, before the channel is destroyed. A refusal or version-mismatch return sends none.
- Stress client: seeds `hello_nonce` from its client index, begins one episode, sends `encodeHello(k_game_version, hello_nonce)`; in its unwrap loop a raw Welcome for which `welcomeRestartsStream` holds resets `m_reliable` to its epoch before the later datagrams of the batch are unwrapped; `adoptWelcome` gets the epoch in `WelcomeFacts`.
- The comment block at `client_session.cpp:208-220` is rewritten for the epoch rule.

### Numbers

| Value | Source |
|---|---|
| `k_leave = 48` | next free type after `k_poll_action = 47` |
| `k_leave_repeats = 3` | audit #11 ("sent 2-3 times"); all three lost at 5 % loss with probability 1.25e-4, the 5 s timeout then releases as today |
| nonce, epoch: u32 | one value per episode; a client begins a few per session |

### Public API sketch

`src/unbound/net/messages.hpp`:

```cpp
k_leave = 48,  ///< client -> server: this connection ends (u32 stream epoch), sent plainly

/// \brief The Hello: the type byte, `version` as u8 year, u8 week, u8 letter (ASCII), then
///   `nonce` as u32 little-endian.
/// \detail Eight bytes. Bytes 0..3 are the version handshake's and never change. `nonce` names
///   the client's Hello episode: every Hello of one reconnect, map wait or first connect carries
///   the same one, and the host's reliable stream for that connection takes it as its epoch.
/// \pre `isValidGameVersion(version)`; otherwise undefined.
std::vector<std::byte> encodeHello(GameVersion version = k_game_version, std::uint32_t nonce = 0);
/// \brief The nonce of a Hello (bytes 4..7), or nullopt when fewer than 8 bytes. Bytes after 7
///   are ignored; the version bytes are not checked.
/// \throws std::runtime_error when the datagram is not a Hello.
std::optional<std::uint32_t> decodeHelloNonce(std::vector<std::byte> const& datagram);

/// \brief The Welcome: the type byte, `u64 agent_id`, `u32 map_generation`, `u32 stream_epoch`
///   (the recipient's host stream epoch: the nonce of the Hello that started it), then the
///   reduced world as before.
/// \detail Layout: the type byte, `u64 agent_id`, `u32 map_generation` (GameHost's count of map
///   changes: the generation every k_game_events batch for this world carries), `u32
///   stream_epoch`, then `serializeWorldState(reduced, k_loadouts | k_per_viewer |
///   k_expiry_ticks, nullptr, agent_id)`, where `reduced` is `world` with only the agent whose id
///   is `agent_id` (none when `world` has no such agent, as for k_unspawned_agent_id), no
///   projectiles, explosions, deployables or rubber patches, and `world`'s head fields (tick,
///   next_deployable_id, rules) and flags. So that agent is in owner form with its loadout, and
///   the Welcome is one datagram (at most k_max_whole_payload_bytes) for any world with at most
///   5 flags. Every other agent's loadout reaches the client as k_agent_loadouts.
std::vector<std::byte> encodeWelcome(std::uint64_t agent_id, WorldState const& world,
                                     std::uint32_t map_generation = 0,
                                     std::uint32_t stream_epoch = 0);
/// \brief The stream epoch a Welcome names (throws on a wrong type or a header cut short).
std::uint32_t decodeWelcomeStreamEpoch(std::vector<std::byte> const& datagram);

/// \brief A k_leave datagram: the type byte, then `stream_epoch` as u32 little-endian.
std::vector<std::byte> encodeLeave(std::uint32_t stream_epoch);
/// \brief The epoch a k_leave names. Bytes after it are ignored.
/// \throws std::runtime_error on a wrong type or fewer than 5 bytes.
std::uint32_t decodeLeave(std::vector<std::byte> const& datagram);
```

`src/unbound/session/joiner_link.hpp`:

```cpp
struct JoinerLink {
    // ... existing fields, then:
    std::uint32_t hello_nonce = 0;   ///< the newest Hello episode's nonce
    std::uint32_t stream_epoch = 0;  ///< the epoch of the host stream held (0 before any)
};
struct WelcomeFacts {
    // ... existing fields, then:
    std::uint32_t stream_epoch = 0;  ///< decodeWelcomeStreamEpoch
};

/// \brief Copies of each k_leave a quitting client sends.
inline constexpr int k_leave_repeats = 3;

/// \brief Begins a Hello episode: `link.hello_nonce` steps by one (wrapping), and once more
///   when the result equals `link.stream_epoch`; returns the new nonce. Pure on `link`.
/// \detail So after it `awaitsHelloAnswer(link)` is true.
[[nodiscard]] std::uint32_t beginHelloEpisode(JoinerLink& link);

/// \brief Whether the client awaits the Welcome of its newest Hello episode:
///   `link.hello_nonce != link.stream_epoch`. Pure.
[[nodiscard]] bool awaitsHelloAnswer(JoinerLink const& link);

/// \brief Whether a Welcome carrying `welcome_epoch` starts the stream of the client's newest
///   Hello episode: `awaitsHelloAnswer(link) && welcome_epoch == link.hello_nonce`. Pure.
/// \detail The client resets its reliable stream to `welcome_epoch` when this holds, before it
///   unwraps any later datagram.
[[nodiscard]] bool welcomeRestartsStream(JoinerLink const& link, std::uint32_t welcome_epoch);

/// \brief Declares an outage: sets `connection_lost`; when it was not set, begins a Hello
///   episode. Returns `link.hello_nonce` (the nonce every outage Hello carries).
[[nodiscard]] std::uint32_t declareConnectionLost(JoinerLink& link);

/// \brief Notes a map-wait re-Hello: sets `map_wait_hello_sent`; when it was not set, begins a
///   Hello episode. Returns `link.hello_nonce`.
[[nodiscard]] std::uint32_t noteMapWaitHello(JoinerLink& link);

/// \brief The epochs a quitting client names in its k_leave copies, in this order:
///   `{stream_epoch}` when `!awaitsHelloAnswer(link)`; `{hello_nonce, stream_epoch}` when it
///   awaits an answer and a Welcome was adopted before (`last_welcome_ns >= 0`);
///   `{hello_nonce}` when it awaits one and none was. Pure.
/// \detail While awaiting, the host holds either the old stream or the new one; naming both
///   reaches whichever it holds.
[[nodiscard]] std::vector<std::uint32_t> leaveEpochs(JoinerLink const& link);
```

`adoptWelcome` Doxygen, added rule: "A Welcome is also stale, and nullopt returned with `link` unchanged, when `welcome.stream_epoch` differs from `link.hello_nonce` while `awaitsHelloAnswer(link)`, or from `link.stream_epoch` otherwise; this is checked before the tick rule, so an outage or a map wait accepts any tick only from the Welcome answering the newest Hello. On adoption `link` becomes {welcome.map_generation, welcome.world_tick_ns, welcome.agent_id, false, false, false, link.hello_nonce (kept), welcome.stream_epoch}."

`src/unbound/server/game_host.hpp`, class bullets (new or reworded):
- "Hello: a Hello naming this build's version but no nonce (`decodeHelloNonce` nullopt) is ignored. A new peer's joiner gets a reliable stream of epoch = the nonce. A known peer's Hello within `k_hello_repeat_min_ticks` of the last answered one is ignored. One whose nonce equals the joiner's stream epoch re-sends session info, Welcome, match state, sim rules, roster and spawn markers and resets the snapshot baselines, and keeps the stream with everything queued and owed on it (no chat replay, no loadout set). One with another nonce resets everything as before and restarts the stream with epoch = the nonce. Every Welcome to a joiner carries its stream epoch."
- "Leave: a k_leave from an admitted joiner naming its stream epoch releases it as if timed out (its k_player_left on the next tick()) and prints `[host] peer <peer> left`; one naming another epoch, or from an unadmitted peer, is ignored."

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at `3f0aabf`: `//src/unbound/net:messages` 212 (142 tests), `//src/unbound/server:game_host` 64, `//src/unbound/session:joiner_link` 15, `//src/unbound/session:client_session` 9. `messages.hpp` is edited once, in step 1, additively: a new enum value, defaulted parameters and new functions; existing calls compile unchanged. The host's exhaustive `handleDatagram` switch needs `case MessageType::k_leave` in that same commit.
Size: about 9 changed files, modules `net`, `server`, `session`, plus `tests/stress`. Existing tests that re-Hello to model a reconnect with `encodeHello()` (nonce 0 twice) now keep the stream; the coder passes a new nonce in each such test (expected in `game_host_test.cc`, `game_host_resync_test.cc`, `game_host_hardening_test.cc`, `snapshot_delta_test.cc`, `net_session_test.cc`; found by their failures). Rough coder turns: 90-120.

### Derived data

- Kernel identity hash, `k_snapshot_format_version`, replay layout: unchanged (no sim, no serialization, Welcome and leave are not recorded).
- Net message layout: changed (Hello, Welcome, `k_leave`). This breaks cross-build play: a build before this part reads only Hello bytes 0..3, so a same-named (2650B) old server admits a new client and then the client misreads the old server's Welcome (no epoch field: the world is read 4 bytes early), and a new server ignores an old client's 4-byte Hello (no nonce). No `k_game_versions` row is cut by this part: no playtest build is handed out until the wire series has merged, and the orchestrator cuts one row after `PLAN-wire-renumber.md` (`docs/ORCHESTRATION.md` "Game version cut").
- Relation test `messages_test.cc` `WelcomeOfACrowdedWorldIsOneDatagramUpToSixFlags` (crowded Welcome at most `k_max_whole_payload_bytes`): current margin 6 B at 6 flags (1186 of 1192, computed from the fixed-width layout in Design "Welcome size", not measured; the decision below does not depend on the exact figure). This part adds the 4 B epoch (margin 2 B at 6 flags) and `PLAN-actions-in-inputs-a.md` up to 10 B more (8 B over at 6 flags), so this part moves the relation to the 5-flag bound: the test becomes `WelcomeOfACrowdedWorldIsOneDatagramUpToFiveFlags` over {0, 2, 5} flags, margin 102 B after this part and 92 B after actions-in-inputs-a (at least 86 B whatever the agent record's size, since today's 6-flag relation passes and a flag record is 100 B). actions-in-inputs-a pins its floor relation on that 5-flag test.
- Issue 26-11-04-15 item (b) closed (the orchestrator edits the file; items (a), (c) stay).
- `docs/status/network.md` lines 13 and 19 (orchestrator); `docs/PLAYTEST.md` P-NET-07 (below).

## Acceptance criteria

1. `encodeHello` writes 8 bytes with the nonce at bytes 4..7; `decodeHelloVersion` of an 8-byte Hello equals the version passed.
2. Every `encodeWelcome` call in `src/unbound/server/game_host.cpp` passes the receiving joiner's `reliable.epoch()`.
3. `GameHost` constructs and resets each joiner's stream with the nonce of the Hello that started it; no other production site sets a host stream's epoch.
4. `client_session.cpp` sets `connection_lost` and `map_wait_hello_sent` only through `declareConnectionLost` and `noteMapWaitHello`, sends every Hello with `joiner_link.hello_nonce`, and resets `reliable` only under `welcomeRestartsStream`.
5. `client_session.cpp` sends `k_leave` only on the stop path, `k_leave_repeats` copies per epoch of `leaveEpochs`.
6. `tests/stress/stress_client.cpp` sends its nonce and resets its stream to its first Welcome's epoch.
7. The `game_host.hpp` class Doxygen carries the two bullets above.
8. The `encodeWelcome` Doxygen names `u32 stream_epoch` in the layout and the 5-flag one-datagram bound; `grep -n "6 flags\|SixFlags" src/unbound/net/messages.hpp src/unbound/net/messages_test.cc` finds nothing.

## Test contract

- `encodeHello`/`decodeHelloNonce`: nonce 0, 1, UINT32_MAX round trip; a 4-byte Hello (the old layout) gives nullopt and its version still decodes; a 7-byte Hello nullopt; bytes after 7 ignored; another type throws.
- `encodeWelcome`/`decodeWelcomeStreamEpoch`: epoch 0 and UINT32_MAX round trip; agent id, map generation and world decode unchanged; a header cut inside the epoch throws. Relation `WelcomeOfACrowdedWorldIsOneDatagramUpToFiveFlags` (replaces the 6-flag test): the crowded world of `messages_test.cc` with 0, 2 and 5 flags, recipient 64, generation 1 and epoch UINT32_MAX, encodes to at most `k_max_whole_payload_bytes`.
- `encodeLeave`/`decodeLeave`: round trip at 0 and UINT32_MAX; 4 bytes throws; trailing bytes ignored.
- `beginHelloEpisode`: steps by one; when `hello_nonce + 1 == stream_epoch` it returns `stream_epoch + 1`; at `hello_nonce` UINT32_MAX with `stream_epoch` not 0 it returns 0; with `stream_epoch` 0 it returns 1. `awaitsHelloAnswer` true right after it, in every class.
- `welcomeRestartsStream`: true only while awaiting and for exactly `hello_nonce`; false for `stream_epoch` while awaiting; false for any epoch when not awaiting.
- `declareConnectionLost`, `noteMapWaitHello`: the first call begins an episode, a second call returns the same nonce and changes nothing.
- `leaveEpochs`: the three classes of the Doxygen.
- `adoptWelcome`: while awaiting, a Welcome with the old epoch is stale whatever its tick or generation, the one with `hello_nonce` adopted (any tick); not awaiting, a Welcome of another epoch is stale even with a newer tick and a new generation, one of `stream_epoch` follows today's tick rule; adoption sets `stream_epoch`, keeps `hello_nonce`, and `awaitsHelloAnswer` is then false.
- `GameHost` (LoopbackLink): a new peer's Welcome and bundles carry its Hello's nonce; a Hello with this version and no nonce gets nothing and creates no joiner; a same-nonce Hello past `k_hello_repeat_min_ticks` re-sends a Welcome with the same epoch, keeps an unacked payload's seq (the next bundle's entries continue the old seqs), replays no chat, and the next snapshot has no base; another nonce restarts seqs at 1 with the new epoch; a client bundle of another epoch delivers nothing to the host (a chat line inside is not routed); `k_leave` with the joiner's epoch releases it (`k_player_left` in the next tick's events, the slot free for a new peer, the line printed), with another epoch nothing happens, from an unadmitted peer nothing happens.
- Smoke (issue 26-11-04-15 (b) scenario, `src/unbound/session/`, LoopbackLink, `GameHost` plus a hand-driven client that follows the `JoinerLink` helpers): the client joins, an outage drops all traffic both ways for longer than the client's outage declaration, the client begins an episode and re-Hellos; a host bundle and a Welcome of the old epoch are delivered to the client after the host has answered the new Hello. The client adopts only the new Welcome, never delivers a payload of the old epoch, and every payload the host queues after the new Hello is delivered once, in order.
- Must not be tested: nonce values the session draws (random), the printed line's exact wording beyond the prefix `[host] peer`, the Welcome's exact byte count (the relation only).

## Playtest steps

Fold into P-NET-07 (no new step): replace "quits via the window close button, rejoins within 3 s" with: "quits via the window close button. Correct: on the host screen the quitter's body is gone and the feed shows its 'left' line within a second of the window closing. Wrong: the body stands still for about 5 s before it goes. Then the client rejoins within 3 s: one row with the kill on both screens, one 'left' feed line (Wrong: zero row, two rows)." No step is superseded.

## Sequencing

1. Shared header, additive, one commit: `messages.{hpp,cpp}`: `k_leave`, the Hello nonce parameter and decoder, the Welcome epoch parameter and decoder (the world now starts 4 bytes later) and the `encodeWelcome` Doxygen with the 5-flag bound, `encodeLeave`/`decodeLeave`; `case MessageType::k_leave: break;` in `game_host.cpp`'s switch; in `messages_test.cc` the 6-flag relation test becomes `WelcomeOfACrowdedWorldIsOneDatagramUpToFiveFlags` over {0, 2, 5} flags with epoch UINT32_MAX, and its comment names the 5-flag bound. Every caller still passes nothing new, so behaviour is today's (nonce 0, epoch 0).
2. `session/joiner_link.{hpp,cpp}`: the fields, `k_leave_repeats`, the five helpers, the `adoptWelcome` rule. Port `joiner_link_test.cc` cases that build links by aggregate initialisation.
3. `GameHost`: nonce to epoch, the same-nonce repeat, Welcome epochs, the leave release and the two doc bullets. Port the tests that re-Hello to model a reconnect (pass a new nonce).
4. `client_session.cpp`: seed and episodes, the Welcome gates in the handshake and the receive loop, the stream construction, the leave on the stop paths, the comment at `:208-220`.
5. Stress client: nonce, first-Welcome reset, `WelcomeFacts::stream_epoch`.

Steps 2 and 3 are independent of each other; 4 needs 2; 5 needs 2. Cannot run in parallel with parts a, c, d, `wire-snapshot-b`, `actions-in-inputs-a` to `-c` or `wire-renumber` (shared files).

## Open questions

None. (A leave removes body and slot at once with no kill credit; the Welcome's one-datagram bound is 5 flags; the game version is cut once after `PLAN-wire-renumber.md`.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; derived data listed, with the crowded-Welcome relation's margin before and after this part and actions-in-inputs-a.
- [x] Playtest change folded into P-NET-07, absolute terms.
- [x] No new playtest ID; issue 26-11-04-15 exists; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius counts measured with `bazel query` at `3f0aabf`.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
