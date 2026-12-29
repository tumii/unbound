# PLAN-net-host-hardening: team request limit, SipHash token, bounded host times, one raw socket helper

Status: ready
Branch: feature/net-leftovers
Pair: high
Backlog source: none; `docs/issues/` 26-12-24-01, 26-12-24-04, 26-12-24-06 and the `src/unbound/net` half of 26-12-24-07

## Goal

Close three small holes between a host and a hostile peer (an unlimited request before the first spawn, a token hash that was not made to hide its key, host times that overflow the client's arithmetic) and keep one copy of the raw UDP test socket.

## Scope

- In: the four issues, in the order of "Sequencing", one commit each.
- Binding: the kernel hashes stay; no byte on the wire or in a recording changes place or meaning (snapshot format 90, game version 2653A); an honest client and host behave as before.
- Out:
  - The times inside a world's entities (`spawn_timestamp`, `last_damage`, `left_map_at`, ...) and `respawn_delay_s`. The coder files them as a new issue in step 3; no fix here.
  - `UdpChannel::hostTag`: unchanged (see Design 2).
  - The `src/unbound/session` half of 26-12-24-07 (`addMeetingDiscs`): another plan.
  - The four tests in `udp_channel_test.cc` that call `::socket` themselves (lines 226, 619, 689, 727).

## Current state

Team requests
- `game_host.cpp:2235-2252` (`k_team_request`): without an agent id `applyTeamRequest` runs at once; with one, a request without a token, or behind a held one, goes to `deferred_team`.
- `deferred_team` is served in `flushDeferredRequests` (2068-2076, called from `tick()` at 2940), which does not look at `agent_id`. A spawn request is held while a team request is (2147, 2077) and is served in the same flush, after it. Dropped in `resetTeamsForNewMode` (1275) and `changeMap` (1397). There is no other use.
- Bucket: `k_team_request_burst` 3, `k_team_request_refill_ns` 1 s (`game_host.hpp:211,215`), one `team_bucket` per joiner (1667).
- `pending_team` (the applied pick of a joiner without id) survives `changeMap`; `resetTeamsForNewMode` keeps it only when `teamKeptAcrossModeChange` holds (1270).
- Client funnel, mode change (`shell/funnel.cpp:124-137`): it keeps its team when the same `teamKeptAcrossModeChange` holds and goes to the loadout step without a new team request; clicking that team again sends nothing either (`pickTeam`, 48-55). Otherwise, and always while watching, it returns to the team step.
- Client funnel, map change: another map restarts it at the team step (`restartFunnelForMapChange`); `/restart` on the same map calls `changeMap` too, but leaves the funnel's team as it is.

Token
- `udp_channel.cpp:44-49` draws a 64-bit secret through `mt19937_64`; `avalanche` (77-84); `tokenForAddress` (90-93), called at 490, 511, 545, 563; secret copied by the move constructor (175) and move assignment (207); member at `udp_channel.hpp:389-402`.
- `hostTag` (313-315) is `avalanche(token)` cut to 32 bits, computed by both ends: the host at 567, the client at 475.

Host times
- `messages.cpp`: `decodePong` (345), `decodeWelcomeWorld` (227-233), `readSnapshotPartHeader` (393-431) take any value.
- The existing checks: `game_events.cpp:322,480` and `round_listing.cpp:22,59`, each with its own constant 2^62.
- The handshake writes `stream_epoch` and `local_id` before it decodes the world (`client_session.cpp:433-436`). A Welcome that throws there leaves the epoch adopted, `welcomeRestartsStream` is false for every later one, and the client waits forever. The joined loop decodes first (881).

Raw sockets: `host_tag_session_test.cc:85-134` (non-blocking, `recv` gives port and bytes), `udp_channel_test.cc:784-834` (100 ms receive timeout, bytes only), and a third copy of the latter in `udp_admission_smoke_test.cc:37-85`.

## Design

### 1. Team requests (26-12-24-01)

- Drop the `!joiner->agent_id` branch: every request takes the one path (`deferred_team || !team_bucket.take(now)` holds it, else it is applied). The bucket is the joiner's own and carries over its first spawn.
- A request over the limit is held, the newest replacing it, and is applied at the next earned token. So the last pick wins at most one refill (1 s) after the click.
- Funnel: a spawn request sent after the last click is held behind the held team request, and both are served in the same `tick()`, team first. An honest player who clicks fast gets a body on the last team at most 1 s later (plus the spawn request interval when it applies), never "pick a team first". The client's spawn retries (`SpawnRetry`) meanwhile replace the held request with an equal one; a retry after the spawn is answered by a Welcome alone ("Repeated and live-body spawn requests").
- A map or mode change must not lose the held request of a joiner without an id: its client may not ask again, and an older pick would win. The held spawn request is dropped as before, and so is every held request of a joiner with an id.
  - `changeMap`: `if (joiner.agent_id) joiner.deferred_team.reset();`. This matters for a restart on the same map; after a change to another map the player picks again, and the newer pick replaces the held one.
  - `resetTeamsForNewMode`: for a joiner without an id, a held `k_join_team` whose team fails `kept()` is dropped (the funnel asks again). Any other held request stays with its role set to `k_flex`, and is served by `flushDeferredRequests` under the new rules, player place check included. Do not write it to `pending_team` here: that would pass by the place check.
  - Accepted: a held auto pick that a mode change overtakes is answered when the funnel no longer waits for it, so the funnel may show the earlier team until the player picks again; the body stands on the auto team.
- A Hello that restarts the stream keeps `deferred_team`, as it keeps `pending_team`.

### 2. Token (26-12-24-04)

- New header-only leaf `src/unbound/net/siphash.hpp`, target `:siphash` (std only); `:net` depends on it. Written from the published algorithm, no library.
- `m_session_secret` becomes a `SipHashKey`. Drawn once in the constructor from four `std::random_device` words, two per half, with no generator in between (`mt19937_64` adds nothing). Copied by both move operations exactly where the old one is, so a moved channel keeps honouring its tokens. Never sent, never logged.
- `tokenForAddress(SipHashKey const&, addr, port)` hashes 6 bytes: `addr` then `port` (both network-order integers as in `sockaddr_in`), each least significant byte first. Token and challenge layouts do not change; a client treats the token as opaque, so older and newer builds of this version still work together.
- `hostTag` needs nothing. Both ends compute it from the token, so another function would change wire bytes. It takes the token, not the secret: whoever reads a tag reads the traffic, and the token in it, already, and from a token SipHash gives no way back to the key. `avalanche` stays for `hostTag` alone; move its comment there and say this.

### 3. Host times (26-12-24-06)

- New header-only leaf `src/unbound/net/wire_time.hpp`, target `:wire_time` (std only), used by `:messages`, `:game_events`, `:round_listing` and `//src/unbound/session:delayed_spool`. The edges `net -> net` and `session -> net` exist (`scripts/dependency_rules.txt:683`). It replaces the two private constants.
- `decodePong`, `decodeWelcomeWorld` and `readSnapshotPartHeader` throw `std::runtime_error("net message: ... out of range")` outside the range. In the part header both `tick_ns` and a present `base_tick_ns` are judged; a base out of range can name no baseline, so nothing is lost. The encoders stay unchanged. `decodePing` stays unchanged: the host only echoes the stamp.
- `DelayedSpool::feed` throws when the decoded world's tick is out of range, before `m_decoder` is replaced (`delayed_spool.cpp:114-115`), so the stream stays unchanged. `makeMatchView` (`session_feed.cpp:223`) subtracts that tick.
- `client_session.cpp:433-438`: decode the world and the action seq floor before anything is written to `joiner_link` or the replay viewer.

Other 64-bit times the client takes from a host, each checked, no change:

| Value | Why it is safe |
|---|---|
| `ActionVerdict::applied_at` | only compared (`game_client.cpp:568,607`) |
| `MatchStateData::phase_ends_ns` | subtracted only when above a world tick >= 0 (`session_feed.cpp:223`) |
| `MatchSummary` and highlight ticks | only compared (`match_summary_layout.cpp:391`, `shell/match_summary.cpp`, `session_feed.cpp:516-545`) |
| `OverviewFrame::tick_ns`, `age_ns` | only printed as JSON (`config_server.cpp:687,710`) |
| `DelayBatch::first_tick` | bounded by `k_last_first_tick` (`delayed_spool.cpp:28,109`) |
| `DelayStateData` | u16 seconds |
| `k_game_events`, `k_round_listing` | already bounded |
| `k_snapshot` | the client session has no case for it; `local_session.cpp:664` reads its own process |

Recordings: `isRecordedMessage` (`stream_memory.cpp:24-43`) is false for `k_pong`, `k_welcome`, `k_snapshot_part` and `k_delay_batch`, and the replay code calls none of the changed decoders. The shared `decodeGameEvents` keeps its bound, and `deserializeWorldState`, which reads a recording's worlds, is not touched. So every valid recording loads as before.

Arithmetic on accepted values (T = 2^62 ns; INT64_MAX is about 2T; one tick = 10 ms):

| Place | Bound |
|---|---|
| `target_ns` at a Welcome and after the handshake (`client_session.cpp:548,1029`) | <= T + 40 ticks (`stampTicksAfterSnapshot` caps at `2 * k_lead_cap_ticks`) |
| `anchoredLeadTargetNs` | adds at most max(40, 30) ticks to a snapshot tick <= T; the target is only compared |
| `target_ns += k_tick_ns` (1581) | passes INT64_MAX only after about 146 years without a snapshot |
| `leadHeadroomTicks` | difference of two values in [0, T + small] |
| `LeadShedder::observe`, `actionPastLateWindow` | a tick >= 0 minus 100 or 20 ticks |
| pong sample (1205) | own clock and stamp both >= 0, so the difference fits; a sample is never above the own clock |
| `pingRttTicks`, `nextRoundTripNs`, `leadMarginTicks`, `setRoundTrip` | samples <= own `steady_clock` (time since boot), so <= 1e18 ns for 31 years of uptime, the documented precondition; `2 * rttvar` <= 2e18 |

Correct two preconditions to that: `anchoredLeadTargetNs` (`input_lead.hpp:69`) becomes "`stamp_ticks` in [0, 2*k_lead_cap_ticks]; `snapshot_ns` in [0, 2^62]; any `target_ns`"; `leadHeadroomTicks` (`lead_shedding.hpp:34`) becomes "both at least 0 (their difference then fits 64 bits)".

New issue file (severity low, next free number of the day): "Times inside a host's world are not bounded". Where: `sync/serialization.cpp` `getTick`/`getOptTick`/`getNanos`. Examples: `physics/projectile.cpp:647`, `physics/vitals_step.cpp:72` subtract them from the world tick; `decodeSessionInfo` takes any double as `respawn_delay_s`, and `spawnHoldFromDelay` rounds it to ns. By reading. The reader is shared with recordings, so the bound must keep every valid one loading. No code link needed.

### 4. Raw socket (26-12-24-07, net half)

- New `src/unbound/net/raw_udp_socket.hpp`, `cc_library` `:raw_udp_socket` with `testonly = True`, deps `//src/unbound/platform:socket`, `:socket_os`, `:socket_types`. All three tests use it, `udp_admission_smoke_test` included: a third copy left behind would keep the defect.
- Opened with `platform::openUdpSocketNoInherit`, bound to 127.0.0.1 on a free port, 65536-byte buffer.

## Public API sketch

```cpp
// src/unbound/net/siphash.hpp
/// \brief The 128-bit key of sipHash24: the published key bytes 0..7 and 8..15, little-endian.
struct SipHashKey {
    std::uint64_t k0 = 0;
    std::uint64_t k1 = 0;
};
/// \brief SipHash-2-4 (Aumasson and Bernstein) of `message` under `key`, 64-bit output. Pure.
/// \detail Any length, 0 included. The published vectors list the output's bytes least
///   significant first.
[[nodiscard]] constexpr std::uint64_t sipHash24(SipHashKey const& key,
                                                std::span<std::byte const> message);

// src/unbound/net/wire_time.hpp
/// \brief The latest time, ns, a client takes from a host's datagram.
/// \detail Half of what 64 bits hold: a time in [0, this] can be shifted by seconds, and two of
///   them subtracted, without overflow.
inline constexpr std::int64_t k_max_wire_time_ns = std::int64_t{1} << 62;
/// \brief Whether `time_ns` lies in [0, k_max_wire_time_ns]. Pure.
[[nodiscard]] constexpr bool isWireTime(std::int64_t time_ns);

// src/unbound/net/messages.hpp (signatures unchanged, contract added)
/// \brief The stamp of a k_pong datagram.
/// \throws std::runtime_error on another type, a truncated datagram, or a stamp outside
///   [0, k_max_wire_time_ns].
std::int64_t decodePong(std::vector<std::byte> const& datagram);
// decodeWelcomeWorld: \throws also when the world's tick is outside [0, k_max_wire_time_ns].
// decodeSnapshotPartHeader, decodeSnapshotPartDelta: \throws also when tick_ns or a present
//   base_tick_ns is outside that range. decode(encode(h, d)) == h holds for every h meeting
//   encodeSnapshotPart's precondition whose ticks lie inside it.

// src/unbound/session/delayed_spool.hpp
// DelayedSpool::feed: \throws std::runtime_error when the world does not decode or its tick is
//   outside [0, k_max_wire_time_ns]; the stream is then unchanged.

// src/unbound/net/raw_udp_socket.hpp (testonly)
/// \brief A loopback UDP socket for datagrams as they are on the wire; closes on destruction.
///   Neither copied nor moved.
class RawUdpSocket {
   public:
    /// \brief A datagram and the loopback port it came from.
    struct Received {
        std::uint16_t from_port = 0;
        std::vector<std::byte> bytes;
    };
    /// \brief Opens the socket on a free port of 127.0.0.1; false when the machine refuses.
    /// \detail `receive_wait` is how long a receive waits for a datagram; 0 = not at all
    ///   (non-blocking).
    /// \pre Called at most once; `receive_wait >= 0`.
    [[nodiscard]] bool open(std::chrono::milliseconds receive_wait = std::chrono::milliseconds{100});
    /// \brief The bound port. \pre open() returned true (for every member below too).
    [[nodiscard]] std::uint16_t port() const;
    /// \brief Sends `datagram` to 127.0.0.1:`to_port`; a refused send is ignored.
    void sendTo(std::uint16_t to_port, std::vector<std::byte> const& datagram) const;
    /// \brief The next datagram, or nullopt when none came within the wait.
    [[nodiscard]] std::optional<Received> receiveFrom();
    /// \brief receiveFrom() without the port.
    [[nodiscard]] std::optional<std::vector<std::byte>> recv();
};
```

`GameHost` Doxygen:
- `game_host.hpp:209-215, 666-672`: "a joiner with an agent id" becomes "a joiner"; "A joiner without an id is not limited." goes; the last sentence becomes "A map or mode change drops held spawn requests and the held team request of a joiner with an id. That of a joiner without an id stays, except that a mode change drops a k_join_team whose team it does not keep (teamKeptAcrossModeChange) and sets the role of any other to k_flex."
- `resetTeamsForNewMode` (1135-1141): add "Held requests: see 'Team request limit'."

Also adapt `udp_channel.hpp:54-59, 389-402` (128-bit secret, SipHash-2-4).

## Blast radius

Files that include the header (text search; a bazel query was not available to the planner): `messages.hpp` 168, `game_host.hpp` 86, `udp_channel.hpp` 29, `input_lead.hpp` 11. All edits there are comments, except one private member type in `udp_channel.hpp`. New code sits in three leaf headers and in `.cpp` files. No derived data: no hash, map, snapshot format or version changes.

## Acceptance criteria

- `git grep -E "26-12-24-0[146]" -- src unbound tests docs/issues docs/status` finds nothing, and `src/unbound/net` does not name 26-12-24-07; the first three issue files are gone.
- `docs/status/network.md` says neither that joiners without an agent id are exempt from the team request limit nor that the token's mix is not cryptographic.
- In `udp_channel.{hpp,cpp}`: `m_session_secret` is a `SipHashKey` filled from `std::random_device` alone (no `mt19937_64`), `tokenForAddress` returns `sipHash24` of the address under it, and `avalanche` is called only by `hostTag`. No test can show this from outside, so the reviewer reads it.
- `grep -rn "<< 62" src/unbound/net --include=*.cpp` finds no private bound; `wire_time.hpp` holds the only one.
- No test under `src/unbound/net` defines a socket class of its own.
- `k_snapshot_format_version`, `k_game_version` and the kernel hashes are untouched in the diff.
- `tools/merge_gate.sh --config=quiet` passes; `//src/unbound/net:udp_admission_smoke_test` (manual) passes once by hand.

## Test contract

Existing tests that assert the old contract; the coder changes them in the same commit:
- Step 1: `game_host_hardening_test.cc` `AnIdLessJoinersTeamRequestsAreNotLimited` is replaced by the cases below. A server or session test that sends more than `k_team_request_burst` requests within one refill, the picks before the first spawn now counted, waits a refill instead; its expectations stay.
- Step 3, `messages_test.cc`: `PingPongRoundTripsAndRejectsCrossDecoding` (stamp -42), `HeaderRoundTripsAcrossItsClasses` (-5, -10), `partHeaderMatrix` and `extremePartHeader`. Use 0, 1, and 2^62 - 1 and 2^62 in place of the negative and int64 extremes. `extremePartHeader` with tick 2^62 and base 0 still attains `k_snapshot_part_header_max_bytes` (zigzag 2^63 takes 10 bytes).

Team request limit (`GameHost`, two-team mode, joiner without an id)
- More than a burst of alternating picks in one poll, then a spawn request: no agent id before the first refill; then the first body stands on the newest pick's team, at most one refill plus the spawn request interval (and two ticks) after the last pick.
- Up to a burst of picks, then a spawn request: the body comes without waiting for a refill, on the last pick's team.
- With no player place free, a joiner that sends many picks in one tick gets at most `k_team_request_burst` `k_team_assigned` in that tick, and at most one more per refill after it.
- Changes while a request is held. Setup, unless a case says otherwise: picks 1, 2, 1 in one poll spend the burst, so team 1 is the applied pick; the fourth request is held; after the change a new spawn request is sent.
  - `changeMap`, fourth pick 2: the body stands on team 2.
  - Mode change (`setModeRules`, then `resetTeamsForNewMode`) from tdm to ctf, fourth pick 2 with a role other than `k_flex`: the body stands on team 2 and the player's role is `k_flex`.
  - The same mode change, fourth request spectate: no agent id within a refill plus the spawn request interval; after a new team pick and spawn request there is one.
  - The same mode change, burst 1, 2, spectate (no applied pick is left), fourth request auto: the spawn request gives a body on a team.
  - tdm to ffa and back to tdm with no tick between, fourth pick 2: no agent id within the same time (ffa keeps neither pick); after a new team pick and spawn request there is one.
- The existing `AMapChangeDropsHeldTeamAndSpawnRequests` and `AModeChangeDropsHeldTeamAndSpawnRequests` (joiners with an id) stay as they are.
- Picks spent before the first spawn count after it: the next request within the refill is held.

`sipHash24`: key bytes 00..0f, message bytes 00, 01, ... of the given length, expected output bytes in the published order. Lengths 0 to 15, checked against OpenSSL's SipHash, so a failing row means a wrong implementation; length 15 is also the paper's example, `0xa129ca6149be45e5`:

```
 0: 310e0edd47db6f72   1: fd67dc93c539f874   2: 5a4fa9d909806c0d   3: 2d7efbd796666785
 4: b7877127e09427cf   5: 8da699cd64557618   6: cee3fe586e46c9cb   7: 37d1018bf50002ab
 8: 6224939a79f5f593   9: b0e4a90bdf82009e  10: f3b9dd94c5bb5d7a  11: a7ad6b22462fb3f4
12: fbe50e86bc8f1e75  13: 903d84c02756ea14  14: eef27a8e90ca23f7  15: e545be4961ca29a1
```

`UdpChannel`
- A challenge is still 9 bytes. The same address gets the same token twice; two ports, and two channels, get different ones.
- After a move construction and after a move assignment a token handed out before still admits its address.

`isWireTime` is true for 0 and 2^62, false for -1, 2^62 + 1 and both int64 extremes. Decoders at the same values: `decodePong`, `decodeWelcomeWorld`, `decodeSnapshotPartHeader` (tick and base apart) and `decodeSnapshotPartDelta` accept 0 and 2^62, and throw on -1, 2^62 + 1 and both int64 extremes. `decodePing` still round-trips any value. `SnapshotIntake::add` with such a part throws and holds no tick.

`DelayedSpool::feed`: a batch whose world tick is -1 or 2^62 + 1 throws and leaves `hasPicture()` and `bytes()` as they were; the same batch with a good tick then continues the stream.

`anchoredLeadTargetNs`: snapshot 2^62 with stamp 40 gives snapshot + 40 ticks for a target of 0 and for one of INT64_MAX.

Client session smoke (`host_tag_session_test.cc`): a forged Welcome overtakes the first real one of the handshake, and the client still gets a body and then takes new snapshots (`play()`: `hasBody`, `expectItTakesNewSnapshots`).
- "Connected" alone proves nothing: a client that adopts the forged Welcome is connected too, and then refuses every honest one as older.
- Forge it with `encodeWelcome` from the real one: its agent id, map generation, stream epoch and action seq floor, with a world tick of 2^62 + 1. Send it with `Relay::signedToClient` (a Welcome is a tagged kind).
- It must go out before the real one is forwarded. `Relay::behind` runs after that, so the relay needs a second hook that runs before `toClient(d)`.

Do not test: the values of `hostTag`, the token of a given address, the secret, the values of the limits.

## Playtest steps

None: the test contract covers every change.

## Sequencing

Each step builds, leaves the tree green and is one commit. In the same commit, delete the closed issue file and all its links (`git grep <id>`, `docs/plans` excepted) and correct every sentence of `docs/status/network.md` that the step makes untrue. Do not touch or stage `.vscode` and `.mcp.json`.

1. **26-12-24-01.** `game_host.cpp` (the case, `changeMap`, `resetTeamsForNewMode`), `game_host.hpp` Doxygen, the existing tests. `network.md` line 15: "joiners without an agent id are exempt" and "map and mode changes drop held team and spawn requests". Run `//src/unbound/server/...`, `//src/unbound/session/...` and `//tests/...`.
2. **26-12-24-04.** `siphash.hpp` with its target; then `udp_channel.{hpp,cpp}`: key type, draw, `tokenForAddress`, comments. `network.md` line 12: the last clause ("the token's mix is not cryptographic", with the issue link) goes.
3. **26-12-24-06.** `wire_time.hpp` with its target; `game_events.cpp` and `round_listing.cpp` onto it; `messages.{hpp,cpp}`; `delayed_spool.{hpp,cpp}`; the handshake order in `client_session.cpp`; the two preconditions; the existing tests; the new issue file.
4. **26-12-24-07, net half.** `raw_udp_socket.hpp` with its target; the three tests onto it (`host_tag_session_test` opens with 0 ms and uses `receiveFrom`); drop BUILD deps and includes no longer used. Remove the link in `host_tag_session_test.cc:86`. If `src/unbound/session/round_listing_smoke_test.cc` still links the issue, cut the issue file down to the `addMeetingDiscs` pair; otherwise delete the file.

Left to the orchestrator at merge: the net header list in `docs/MAP.md:168` (add `siphash.hpp`, `wire_time.hpp`).

## Open questions

None.
