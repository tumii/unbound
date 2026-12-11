# PLAN-server-hardening-b: the joined client sends spawn requests reliably, retries a lost Welcome, and trusts raw refusals and token challenges only while unadmitted or re-handshaking

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md (§3 developer decisions; area "timing" items #16 client part and #22 low step) plus the audit docs/reports/2026-12-10-netcode-16v16-audit.md. The developer's standing rule: "local feel must be ping independent: shots fired fire exactly when and where I press them; late external forces are fine and may be blended toward the truth; the truth is with the server; remotes are NOT rewound and never shown in the past."
Concept sources: none (transport robustness; no guidance row covers spawn or refusal traffic).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part b of three. Depends on `PLAN-server-hardening-a.md` merged first: the host answers a repeated identical spawn request with a Welcome re-send only, rate-limits spawn requests, and sends kicks through the joiner's reliable stream. Without part a, this client would ignore every kick. Also depends on `PLAN-net-adaptive-resend-c.md` (client stream config, ping samples, `awaitsReliableRestart`), which lands before this plan.

## Goal

A spawn click reaches the server even when the request or its Welcome is lost: the request rides the reliable stream, and a lost Welcome is asked for again. A third party that can forge the server's address can no longer end a running session with one `k_join_refused`, or break its input for seconds with a fake token challenge. Both stay honoured where they are needed: before the first Welcome, and while the client re-handshakes (connection declared lost, or a map-wait re-Hello sent).

## Scope

- In:
  - Every spawn request the joined client sends goes through its reliable stream: the picker's (reserve-only included) and the duel promotion's.
  - A non-reserve request arms a `SpawnRetry`. If no Welcome is adopted within `max(k_spawn_retry_min_rto_ns, k_spawn_retry_rto_factor x stream RTO)`, the same request goes again through the reliable stream, with the wait doubling per re-send, at most `k_spawn_retry_max_resends` (5) re-sends. It retries only while the client has no body or its body is in spawn hold. Any adopted Welcome disarms it.
  - `UdpChannel::setAcceptChallenge(bool)`: on a `connectTo` channel, a token challenge is consumed only while accepted. The joined client accepts one only while it is re-handshaking: `connection_lost`, or a map-wait re-Hello sent (`map_wait_hello_sent`). During the handshake (before the first Welcome) it accepts, as today.
  - The joined client's main loop drops a raw (not reliable-unwrapped) `k_join_refused` unless it is re-handshaking (same rule). During the handshake a raw refusal is honoured as today. A refusal delivered by the reliable stream (part a's kick) is honoured always.
  - `acceptsUnauthenticatedControl(JoinerLink const&)` names that rule once, for both uses. It equals adaptive-resend c's `awaitsReliableRestart(link)`: exactly the states in which the client has sent a Hello that resets the host's stream for it and skips the host's reliable envelopes, so the reliable path cannot carry a refusal and the host answers like a fresh admission. That is how this plan reads the decision "only while unadmitted or connection-lost": a map-wait re-Hello is the same re-handshake as a reconnect's.
  - Comment fixes where the code says a spawn request is unreliable (`client_session.cpp`, `ui/duel_spawn.hpp`).
- Out (non-goals and follow-ups):
  - Host behaviour: part a. Admin password and the dedicated server's fatal exit: part c.
  - The stress client (`tests/stress/`) keeps its raw spawn requests and its own 500 ms retry; the host accepts both.
  - Honouring raw control while merely awaiting a map-change Welcome (`awaiting_map_welcome` without a re-Hello sent): not done. The host's stream is intact then, so part a's reliable kick reaches the client.
  - Authenticating every server datagram: not decided; out.
  - No `k_game_version` bump.

## Current state

Cited on main at 89bfe67. `PLAN-net-adaptive-resend-c.md` and the other netcode plans land before this one and move lines in `client_session.cpp`; find code by the quoted expressions.

- `src/unbound/session/client_session.cpp:1072-1078`: a picked respawn becomes `SpawnRequestData request = spawnRequestFor(...)` and goes out raw (`link.send(encodeSpawnRequest(request))`, `:1077`).
- `:1080-1092`: the duel promotion re-request (`spawn_intent.poll`, `ui::DuelSpawnIntent`, 1 s retry in `src/unbound/ui/duel_spawn.hpp:55-58`) goes out raw (`:1090`). The comment at `:1080-1083` and `k_duel_spawn_retry_ns`'s doc say a spawn request is unreliable.
- The team pick already rides the reliable stream (`:1094-...`). The stream is `ReliableStream reliable` (`:476`; part c of adaptive-resend gives it `joinedClientReliableConfig()` and feeds ping samples through `addRttSample`, so `reliable.rtoTicks()` follows the round trip). It is drained twice per loop (`:996`, `:1215`) with `reliable_now_ticks`, one tick per 10 ms loop.
- The host dispatches unwrapped reliable payloads through the same `handleDatagram` switch as raw ones (`game_host.cpp:1704-1741`), so a reliable `k_spawn_request` needs no host change.
- Receive loop `:616-632`:
  - Every raw datagram passes `reliable.unwrap(std::move(raw), &datagrams)`, which hands back non-reliable datagrams unchanged and the inner payloads of envelopes. A raw `k_join_refused` and a reliable one therefore both reach the dispatch switch, and `case MessageType::k_join_refused` (`:942-958`) ends the session for either.
  - While `reliable_restart_pending` (connection lost or map-wait Hello sent) raw `k_reliable` envelopes are skipped (`:619-627`).
- `case MessageType::k_welcome` (`:638-...`): `adoptWelcome(joiner_link, ...)` (`src/unbound/session/joiner_link.hpp:47-69`) returns nullopt for a stale Welcome (`:648`), otherwise the client is rebuilt.
- Map wait: while `client` is empty after a map change, the loop's `if (!client)` branch (`:1016-1029`) re-Hellos every 500 ms when `awaiting_map_welcome` (setting `map_wait_hello_sent`) and `continue`s before the liveness check, so `connection_lost` is never set in that state.
- Liveness: `joiner_link.connection_lost = true` after 3 s without a server datagram (`:1033-1037`). Outage mode sends one Hello per second and nothing else (`:1045-1052`). An adopted Welcome clears `connection_lost` (`adoptWelcome`).
- Handshake loop (`:350-410`): Hellos until the first Welcome; a raw `k_join_refused` there ends the attempt (`:376-389`).
- `src/unbound/net/udp_channel.cpp:353-360`, `receive()`: on a `connectTo` channel (`m_peers_fixed`), ANY 9-byte datagram from the peer whose first byte is the challenge tag replaces `m_learned_token` and is not delivered. The doc is `udp_channel.hpp:118-128` (`sendQuery`) and the class comment `:49-69`. The client session's channel is `UdpChannel link` (`client_session.cpp:192`), its own instance; the server browser's queries use other instances.
- `src/unbound/session/joiner_link.hpp`: `JoinerLink`, `adoptWelcome`, `acceptsGameEvents`; target `//src/unbound/session:joiner_link` (deps `//src/unbound/net:messages`), shared with the stress client.
- `src/unbound/shell/death.hpp:94-99` `spawnHeld`: a body is held while `live.vitals.spawn_hold_remaining_ns > 0`. The session's own body test is `worldHasAgent(client->state(), joiner_link.local_id)` (`client_session.cpp:1085-1086`).

## Design

Modules: `net` (`udp_channel`), `session` (`joiner_link`, new `spawn_retry`, `client_session.cpp`), `ui` (one comment in `duel_spawn.hpp`). New target `//src/unbound/session:spawn_retry` (deps `//src/unbound/net:messages`, `//unbound/state:world`, `//unbound/kinematics:tuning`); `:client_session` gains it. Every edge is already allowed (`session -> net`, `session -> state`, `session -> kinematics`).

### Spawn requests

In `client_session.cpp`:
- `:1077` becomes `reliable.send(encodeSpawnRequest(request))`. When `!request.reserve_only`, follow it with `spawn_retry.arm(request, nowNs(), spawnRetryRtoNs(reliable.rtoTicks()))`.
- `:1090` becomes `reliable.send(encodeSpawnRequest(*last_spawn_request))` (no arm; the promotion keeps its own 1 s intent).
- Right after the promotion block, still inside the non-outage branch: `if (std::optional<SpawnRequestData> const again = spawn_retry.poll(nowNs(), spawnRetryAllowed(client->state(), joiner_link.local_id))) reliable.send(encodeSpawnRequest(*again));`.
- In `case MessageType::k_welcome`, after `if (!adoption) break;`: `spawn_retry.clear();`.
- The post-predict drain (`:1215`) sends what was queued in the same loop, so the happy path adds no latency.
- The outage branch never polls; the reconnect's Welcome clears the retry.
- A map change's stream reset discards a queued request, which is obsolete then, and its Welcome clears the retry.
- Rewrite the comments at `:1064-1071` and `:1080-1083` to describe the reliable send and the retry.
- In `ui/duel_spawn.hpp`, `k_duel_spawn_retry_ns`'s `\detail` becomes: "The request rides the reliable stream, but its answer, a Welcome, is a plain datagram, and warmup will not end without us: a lost Welcome must not strand the whole ladder."

### Retry timing

- `rto_ns = max(k_spawn_retry_min_rto_ns, k_spawn_retry_rto_factor * stream_rto_ticks * k_physics_tick_ns)`. The client stream's `rtoTicks()` is the RFC 6298 timeout from ping samples (`srtt + max(2, 4 rttvar)` ticks, clamped to 10..100 ticks by `joinedClientReliableConfig()`). It is sized for a one-datagram ack, with two ticks of slack. A Welcome is a multi-fragment full world that leaves after a host poll, so on a steady link it can need more than that.
- The factor 2 is an engineering choice to make a premature retry rare. A premature retry is not free: part a answers it with a second Welcome, at least `k_spawn_request_min_interval_ns` after the first, and the client adopts that Welcome as a full rebuild (input history, smoother and lead target reset). That is invisible during a spawn hold. With `respawn_delay_s = 0`, though, it would drop the own predicted rounds and movement of a body already in play, which the feels-local rule forbids. Recovery from a really lost Welcome is slower by one RTO, while the player has no body yet. The floor stays as a guard for a stream whose own minimum is lower.
- Re-send k (1-based) is due `rto_ns << (k - 1)` after the previous send (the arm or re-send k-1, at the `now_ns` it was sent). On a LAN (stream RTO at its 10-tick floor, so `rto_ns` = 200 ms) five re-sends go out at 200, 600, 1400, 3000 and 6200 ms. That outlasts the default 3 s hold, and part a answers an identical request for a live body with a Welcome whatever its hold.
- After the fifth re-send the retry disarms. A player still in the picker can click again.

### Raw control datagrams

- `UdpChannel` gains `bool m_accept_challenge = true` and `setAcceptChallenge(bool)`. In `receive()` the challenge branch (`:356-360`) still recognises the datagram. When not accepted, it drops it (`continue`) without touching `m_learned_token`.
- `joiner_link.hpp` gains `acceptsUnauthenticatedControl(link)`, which returns `awaitsReliableRestart(link)` (adaptive-resend c, same header).
- In `client_session.cpp`'s main loop, as the first statement of each iteration, before `link.receive()`: `link.setAcceptChallenge(acceptsUnauthenticatedControl(joiner_link));`. The handshake loop never calls it, so the default (accept) holds there.
- In the raw receive loop, inside its `try`, before the restart check and `unwrap`: if `!raw.empty()`, `messageType(raw) == MessageType::k_join_refused` and `!acceptsUnauthenticatedControl(joiner_link)`, then `continue` (dropped, not recorded). Compute `messageType(raw)` once for this check and the restart check.
- Recovery is unchanged. A server restart or NAT rebind silences the server for 3 s, which sets `connection_lost`. The client then accepts the new challenge and any refusal, Hellos, and is welcomed again. A host that restarts while the client waits for a map-change Welcome is met by the map-wait re-Hello (`map_wait_hello_sent`; that loop branch never declares `connection_lost`), so accepting the challenge there keeps today's recovery instead of Helloing forever with a dead token. A kick in that state still ends the session through the raw copies.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_spawn_retry_min_rto_ns` | 100 ms | analysis #16 step 2 (verifier-approved): floor of the retry timeout | `session/spawn_retry.hpp` |
| `k_spawn_retry_rto_factor` | 2 | engineering choice (see Retry timing): a Welcome needs more than the ack-sized stream RTO, and a premature retry rebuilds the client | `session/spawn_retry.hpp` |
| `k_spawn_retry_max_resends` | 5 | analysis #16 step 2: 6.2 s of retries on a LAN, beyond the default 3 s hold | `session/spawn_retry.hpp` |
| backoff | x2 per re-send | analysis #16 step 2 | `SpawnRetry::poll` |

### Public API sketch

`src/unbound/session/spawn_retry.hpp` (new):

```cpp
/// \brief Floor of the wait before a non-reserve spawn request is sent again for want of a
///   Welcome.
inline constexpr std::int64_t k_spawn_retry_min_rto_ns = 100'000'000;

/// \brief Multiple of the reliable stream's retransmission timeout that the first retry waits.
/// \detail The stream's timeout is sized for a one-datagram ack; a Welcome is a fragmented full
///   world, and a retry that overtakes it makes the host send a second Welcome, which the client
///   adopts as a rebuild.
inline constexpr std::int64_t k_spawn_retry_rto_factor = 2;

/// \brief Re-sends of one armed spawn request before the retry gives up.
inline constexpr int k_spawn_retry_max_resends = 5;

/// \brief The first retry wait for a stream whose retransmission timeout is `stream_rto_ticks`
///   (ReliableStream::rtoTicks(), in ticks of k_physics_tick_ns):
///   max(k_spawn_retry_min_rto_ns, k_spawn_retry_rto_factor * stream_rto_ticks *
///   k_physics_tick_ns).
/// \pre `stream_rto_ticks >= 0`; a negative value yields k_spawn_retry_min_rto_ns.
[[nodiscard]] std::int64_t spawnRetryRtoNs(std::int64_t stream_rto_ticks);

/// \brief Whether the server would still honour a non-reserve spawn request from the client
///   playing `local_id` in `world`: true when `local_id` is k_unspawned_agent_id, when `world`
///   has no agent with that id, or when that agent's live.vitals.spawn_hold_remaining_ns is
///   above 0; false for a body whose hold is 0. Pure.
[[nodiscard]] bool spawnRetryAllowed(WorldState const& world, std::uint64_t local_id);

/// \brief Re-sends a non-reserve spawn request whose Welcome never came, with a doubling wait.
/// \detail Disarmed after construction. Time is any monotonic nanosecond clock the caller uses
///   for every call.
class SpawnRetry {
   public:
    /// \brief Arms the retry for `request`, just sent at `now_ns`: the first re-send falls due
    ///   at `now_ns + rto_ns`. Replaces an armed request and restarts the count.
    /// \pre `rto_ns >= 1`; otherwise behaviour is unspecified.
    void arm(SpawnRequestData const& request, std::int64_t now_ns, std::int64_t rto_ns);

    /// \brief Disarms (a Welcome was adopted, or the request is moot).
    void clear();

    /// \brief Whether a request is armed.
    [[nodiscard]] bool armed() const;

    /// \brief The request to send again now, or nullopt.
    /// \detail Disarmed: nullopt. Armed and `may_retry` false: disarms, nullopt. Armed and
    ///   `now_ns` before the due time: nullopt. Otherwise returns the armed request; this is
    ///   re-send k (1-based) and the next falls due at `now_ns + (rto_ns << k)`; after re-send
    ///   k_spawn_retry_max_resends it disarms instead. With rto 100 ms armed at 0 and polled
    ///   every 10 ms, re-sends come at 100, 300, 700, 1500 and 3100 ms, then never.
    [[nodiscard]] std::optional<SpawnRequestData> poll(std::int64_t now_ns, bool may_retry);
};
```

`src/unbound/session/joiner_link.hpp`:

```cpp
/// \brief Whether a joined client honours the server datagrams that no sequence protects: a raw
///   k_join_refused (one not delivered by the reliable stream) and the transport's token
///   challenge (UdpChannel::setAcceptChallenge).
/// \detail True exactly while `link.connection_lost || link.map_wait_hello_sent` (the same
///   states as awaitsReliableRestart): the client has sent a Hello that restarts the host's
///   stream for it, so it is re-handshaking and the reliable path cannot carry a refusal.
///   Otherwise an admitted client takes both only from the reliable stream or not at all, so a
///   forged datagram from the server's address can neither end its session nor replace its
///   token. `awaiting_map_welcome` alone does not count. Before the first Welcome (the
///   handshake) the session honours both without asking. Pure.
[[nodiscard]] bool acceptsUnauthenticatedControl(JoinerLink const& link);
```

`src/unbound/net/udp_channel.hpp` (also reword `sendQuery`'s "receive() treats ANY 9-byte datagram ... as a challenge" to "while challenges are accepted (setAcceptChallenge)", and add one line to the class comment's admission-token bullet):

```cpp
/// \brief Client side (connectTo): whether receive() consumes a token challenge from the peer.
/// \detail On (the default): every 9-byte datagram from the connectTo peer whose first byte is
///   the challenge tag is consumed: never delivered, and its last 8 bytes replace the learned
///   token. Off: such a datagram is dropped: never delivered and the learned token unchanged.
///   Every other datagram is unaffected either way. On a channel without connectTo it has no
///   effect.
void setAcceptChallenge(bool accept) { m_accept_challenge = accept; }
```

### Blast radius

- `src/unbound/net/udp_channel.hpp` (`//src/unbound/net:net`): 74 rdeps. One inline setter, one member and Doxygen. Commit of its own (step 1).
- `src/unbound/session/joiner_link.hpp` (`//src/unbound/session:joiner_link`): 14 rdeps.
- `src/unbound/ui/duel_spawn.hpp` (`//src/unbound/ui:duel_spawn`): 17 rdeps, comment only.
- `src/unbound/session/spawn_retry.hpp` (new `:spawn_retry`): 0 rdeps today, 1 after (`:client_session`, 9 rdeps, `.cpp` only).
- Size: about 9 non-test files (`udp_channel.{hpp,cpp}`, `joiner_link.{hpp,cpp}`, `spawn_retry.{hpp,cpp}`, `session/BUILD.bazel`, `client_session.cpp`, `duel_spawn.hpp`) plus tests (`udp_channel_test.cc`, `joiner_link_test.cc`, new `spawn_retry_test.cc`, `client_session_test.cc`). Three modules, one of them a comment. About 50-80 coder turns.

### Derived data

None. Message layouts, `k_game_version`, the kernel identity hash, snapshots and replays are unchanged. A spawn request inside a reliable envelope is the existing envelope format.

## Acceptance criteria

- `client_session.cpp` sends no `encodeSpawnRequest` through `link.send`; both spawn-request sites use `reliable.send`.
- A non-reserve request arms the retry; a reserve-only one does not; an adopted Welcome disarms it.
- `SpawnRetry` re-sends at the documented times, at most `k_spawn_retry_max_resends` times, and never while `may_retry` is false. A false `may_retry` disarms it.
- `spawnRetryRtoNs` never returns less than `k_spawn_retry_min_rto_ns` and returns `k_spawn_retry_rto_factor * stream_rto_ticks * k_physics_tick_ns` above it.
- `spawnRetryAllowed` is true for no body or a held body and false for a body with hold 0.
- A `connectTo` `UdpChannel` with `setAcceptChallenge(false)` keeps its learned token across a challenge; with `true` it learns the challenge's token.
- In the joined client's main loop, the channel accepts challenges exactly while `acceptsUnauthenticatedControl(joiner_link)`.
- In the joined client's main loop, a raw `k_join_refused` ends the session only while `acceptsUnauthenticatedControl(joiner_link)`; one delivered through the reliable stream ends it always; the handshake's raw refusal handling is unchanged.
- `acceptsUnauthenticatedControl(link) == awaitsReliableRestart(link)` for every combination of the three flags.
- With part a in place, a joiner whose first spawn Welcome is lost gets its body without a second click.
- The comments that call spawn requests unreliable are gone.

## Test contract

- `SpawnRetry` (`spawn_retry_test.cc`), using the constants by name:
  - disarmed polls return nullopt;
  - armed at t0 with rto R: nullopt before t0 + R, the request at t0 + R, then at the doubling schedule measured from each actual poll time;
  - exactly `k_spawn_retry_max_resends` re-sends, then `armed()` is false;
  - `may_retry == false` disarms at once, even when due;
  - `clear()` disarms;
  - re-arming mid-schedule restarts the count and the wait;
  - the returned request equals the armed one field for field.
- `spawnRetryRtoNs`: 0 ticks gives the floor; a tick count whose product with `k_spawn_retry_rto_factor` and `k_physics_tick_ns` exceeds the floor gives that product; a negative count (precondition violation) gives the floor.
- `spawnRetryAllowed`: `k_unspawned_agent_id`; an id absent from the world; a held body (`spawn_hold_remaining_ns > 0`); a body with hold 0 (false); another agent held while the local one is not (false).
- `acceptsUnauthenticatedControl`: the eight combinations of `connection_lost`, `awaiting_map_welcome` and `map_wait_hello_sent`: true exactly when `connection_lost` or `map_wait_hello_sent`; `JoinerLink{}` gives false.
- `UdpChannel` (`udp_channel_test.cc`, following `SendQueryAppendsZerosUntilAChallengeTeachesTheToken`): a server channel with a query responder; a client `connectTo` channel with `setAcceptChallenge(false)` sends a query, receives the challenge, sends a second query that still carries 8 zero bytes and draws another challenge, not the answer. Then with `setAcceptChallenge(true)` the next challenge teaches the token and the following query is answered. The challenge datagram is never delivered by `receive()` in either mode.
- `client_session_test.cc`, through `runClientThread` against a `GameHost` on a real `UdpChannel` (as `RunClientThreadSpawnTest` does):
  - Lost Welcome smoke: the host's `Channel` is wrapped in a test decorator that drops the first `k_welcome` naming a real agent id. A spawn pick through the respawn buffer still gives the joiner's view a body within 2 s.
  - Raw refusal ignored: after the joiner is admitted and spawned, the host's channel sends it a raw `k_join_refused(k_kicked)`. The client is still running 0.5 s later, with no refusal in its connect progress. Then `host.kickAgent(id)` ends it with the kicked refusal in its view.
  - No premature retry: on a loss-free link, one spawn pick is answered by exactly one `k_welcome` naming the joiner's id (count them in the host channel decorator) within 1 s.
- Do not test: the floor and max-resend values themselves (use the constants), the stream's RTO formula (part of adaptive-resend), the exact log text.

## Playtest steps

- P-NET-90 Spawn and kick over a lossy link. Two Linux machines on one LAN. Machine A runs `./play --host` on `drop`, `game_mode = tdm`, `bots = 0`, `respawn_delay_s = 3`. Machine B adds 15 % loss on its LAN interface (`sudo tc qdisc add dev <iface> root netem loss 15%`; remove it afterwards with `sudo tc qdisc del dev <iface> root`), then joins with `./play --connect <A's IP>`. On B: pick a team and spawn, then press K and respawn; repeat ten times, half on the same spot, half on a new one. Then A types `/force <B's name> kick`.
  - Correct: every spawn click gives B its body within about one second (the countdown shows and runs out normally); a same-spot click during the countdown does not restart it, a new-spot click does; after the kick B shows "ended the session" and "you were kicked" within about a second.
  - Wrong: a click that does nothing until clicked again; B's body appears at full health somewhere else while alive; the kick leaves B playing, or B shows "connection lost" and then rejoins.
  - Over-corrected: two or more spawn-screen rebuilds (picker flicker) for one click on a loss-free link.

Supersedes no step. P-NET-15 (kick on a clean link) stays.

## Sequencing

1. `net/udp_channel.{hpp,cpp}`: `setAcceptChallenge`, the member, the `receive()` branch, the doc rewording.
2. `session/joiner_link.{hpp,cpp}`: `acceptsUnauthenticatedControl`.
3. `session/spawn_retry.{hpp,cpp}` and its `cc_library` and test target; `:client_session` gains the dep.
4. `session/client_session.cpp`: reliable spawn sends, the retry, the challenge switch, the raw-refusal filter, the comment rewrites; `ui/duel_spawn.hpp` comment.

Steps 1-3 are independent of each other. Step 4 conflicts textually with every plan that edits `client_session.cpp` (adaptive-resend c, own-reconcile, own-shot-feedback, correction-blending, provisional-hit-marker), which all land first. Part a must be merged before this part merges.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here; derived data listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist (P-NET-90: the netcode plans drafted alongside use P-NET-51 to P-NET-73 and still renumber in review, so this step sits well above them; the orchestrator renumbers it at landing if another plan took it); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
