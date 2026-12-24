# PLAN-net-compact-datagrams: one uplink datagram per tick, events before snapshots

Status: ready
Branch: feature/netcode-review
Pair: high
Backlog source: none; piece NR-8 of `docs/plans/PLAN-RUNWAY-netcode-review.md`, finding B4 of `/ai/unbound/docs/reports/2026-12-22-netcode-review.md` (untracked, main checkout). Needs NR-4, NR-7 and NR-11 (`PLAN-net-beam-counter.md`) merged.
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

NR-8 is two plans. This one is the first. `PLAN-net-datagram-tag.md` is the second: the proof of origin on host datagrams (L4) and the buffer in `UdpChannel::receive` (C4). **The boundary: nothing in `net/udp_channel.*` changes here, nothing in the message formats changes there.** Each leaves the branch green without the other.

## Goal

A client sends up to three datagrams per tick: its inputs, an ack of the reliable stream, and at 20 Hz an ack of a snapshot. After this plan the inputs carry both acks, so a normal tick sends one datagram.
That halves the packets a server receives, about 210 to about 102 per client and second, and takes about 4 KB/s per client off the uplink, headers included. A lost ack is repaired by the next tick.
Also, the host sends the events of a snapshot tick before the snapshots, not behind them.

## Scope

- In:
  - `k_inputs` carries the ack unit of the reliable stream and the newest snapshot tick the client holds as a baseline;
  - `ReliableStream` hands out its ack unit and takes a foreign one;
  - the message `k_snapshot_ack` is retired;
  - on a snapshot tick `GameHost::tick` sends the reliable bundles of the live joiners before the first snapshot;
  - the client's snapshot intake starts with the map generation of the handshake's Welcome;
  - the stress harness counts what the clients send.
- Out:
  - reliable payloads inside `k_inputs` (decision 3);
  - the downlink formats, the ack flush at the end of `GameHost::poll`;
  - a snapshot part and a bundle in one datagram, `sendmmsg` / `recvmmsg` (see "Follow-ups");
  - everything in `net/udp_channel.*`.

## Current state

Read on the branch after NR-7. NR-11 adds the reliable uplink message `k_beam_hit`; where a name differs, follow the merged code.

**What a client sends.**

| Datagram | Where | How often |
|---|---|---|
| `k_inputs` | `session/client_session.cpp`, "Ship the recent stamped controls" | every loop with a non-empty `input_history`, 100/s |
| `k_reliable` without entries | same file, `drainOutgoing` in "Reliable sub-stream", behind the receive block | every loop in which a bundle with entries arrived |
| `k_snapshot_ack` | same file, loop over `snapshot_intake.rememberComplete()` | 20/s |
| `k_reliable` with entries | a second `drainOutgoing` directly behind `k_inputs` | a spawn, a chat line, a team pick, and the early copies |
| `k_ping` | on its cadence | 2/s |

The stress client does the same in `tests/stress/stress_client.cpp` (`run`, `applySnapshotParts`).

**The formats.**
- `net/reliable_bundle.hpp`: `ReliableAck` (epoch, cumulative ack, 32-bit mask), `appendReliableAck`, `readReliableAck`. The header includes `net/messages.hpp`, so `messages.hpp` cannot include it.
- `ReliableStream::applyAck` and `ackUnit` are private; `onBundle` checks the epoch before `applyAck`.
- `encodeInputs`: type, `varint c`, c bytes of controls, then the action part, which runs to the end. It adds whole runs of actions while the datagram stays within `k_max_whole_payload_bytes`.
- `encodeSnapshotAck`: type and an i64. It names no map generation.

**A fault in the lines this plan builds on.** `SnapshotIntake` starts at generation 0, and the only `setMapGeneration` in `session/` is in the main loop's `k_welcome` case. The handshake before that loop consumes the first Welcome and sets only `joiner_link.map_generation`. So on a server that has changed its map before, a client drops every snapshot part until a later Welcome, normally its first spawn; one that only watches never gets a snapshot. The stress client is not affected: its first Welcome takes the same case as all others.

**The host.** `GameHost::handleDatagram`:
- `k_inputs` is only decoded for a joiner with an agent id. A spectator without a body sends `k_inputs` too; they are ignored.
- `k_snapshot_ack` counts only for a tick in `joiner.sent`, gives one round-trip sample per sent snapshot, and raises `last_acked_ns`. The blind window of an action reads `last_acked_ns`; today the ack is sent before the inputs of the same loop.

**The other users of `k_inputs`.**

| User | What it does | Change |
|---|---|---|
| `session/local_session.cpp` (simulated ping) | sends `encodeInputs({controls}, actions)` through a `LoopbackLink` and reads controls and actions; no reliable stream, full snapshots | none; default acks, ignored |
| Recordings | own actions are recorded as `k_actions`; no file holds `k_inputs`, `k_snapshot_ack` or `k_beam_hit` | none |
| Delayed joiner | gets delay batches reliably and no snapshots; its client keeps predicting an empty world and sends inputs | acks ride there; no snapshot tick |

**When there are no inputs.** After an announced map change the client has no `GameClient` until the Welcome comes; after an outage it only sends Hellos. The stress client sends none before it plays.

**The order in a host tick.** `GameHost::tick` queues the tick's events on the reliable streams, then sends every joiner its snapshot, then the slow broadcasts, and drains the reliable streams last. `drainOutgoing` may be called twice in one tick: its Doxygen promises that the second call repeats no copy.

**Enum rule** (`MessageType`): values are dense. A change that retires a member moves the highest one into the freed value, in a series that cuts a game version. This branch does.

### Numbers from the current runs

`after1.txt` to `after3.txt` of NR-6b: 32 clients, `ubd_drop`, 30 s, 60 ms, 5 ms jitter, no loss; medians. Averages over t >= 300.
- Into the host 8.77 KB/s per client (8980 B/s, tokens included). Out of it 26.0 KB/s.
- The clients received 92,565 bundles, about 100 per second each. With 5 ms jitter some loops get none and some two, so about 90 of 100 loops owe an ack (**estimate**; the harness does not count the uplink today).

| Per client and second | Now | After |
|---|---|---|
| `k_inputs` | 100 x 70.7 B | 100 x 79.7 B |
| bare ack | 90 x 17 B | 0 |
| `k_snapshot_ack` | 20 x 17 B | 0 |
| `k_ping` | 2 x 17 B | 2 x 17 B |
| Datagrams | 212 | 102 |
| Payload with token | 8980 B | 8000 B (-11 %) |
| With 28 B of IP and UDP header | 14.9 KB | 10.9 KB (-27 %, 4.0 KB/s) |

The host handles about 3,300 packets a second instead of 6,800 at 32 clients. In `ph_32.txt` of the report's probe `receive()` took 67 µs per tick for about 68 datagrams, so about 1 µs each: some 35 µs per tick less, 7 % of the present 0.47 ms (**estimate**). The report expected 5 KB/s per client; the difference is that the acks still cost bytes inside the inputs.

## Design

### Decisions

Nobody could be asked while this was written; the developer delegated these.

1. **Every `k_inputs` carries the ack unit, owed or not.** No flag, one layout. In a match an ack is owed in nearly every tick, so this costs nothing there. In a quiet session it costs 7 bytes a tick, and a lost ack no longer waits for the host's resend.
2. **The snapshot ack is a state, not an event.** Every `k_inputs` names the newest tick the client remembers as a baseline. Older ones completed in the same batch are not named; the host only uses the newest. A lost one is repaired 10 ms later, so under loss the delta base stays fresher than today. It measures the round trip only when no gap came before it, see "The round-trip sample of a snapshot".
3. **Reliable payloads keep their own datagrams.** When one waits, it goes out right behind the inputs of the same loop, as today. They are rare (a spawn, a chat line, a team pick). Putting them into `k_inputs` would mean a second carrier for entries, their packing against the actions, and their loss evidence. It would save nothing measurable.
4. **The old bare ack stays for loops without inputs.** `drainOutgoing` returns it when an ack is still owed. That is the map wait of the client, and every state of the stress client but playing.
5. **`k_snapshot_ack` goes away.** No production code would send it any more. A snapshot ack in a loop without inputs has no use: the client then waits for a Welcome that clears the baselines.
6. **The snapshot ack counts only for the host's map generation.** `k_inputs` names it already. Today a late ack of the old map can hit a tick of the new one.
7. **The reliable ack counts in every generation, but only for the stream's epoch.** The stream lives on across a map change. A unit of another epoch (inputs still on their way when a reconnect restarted the stream) is dropped and counted in `foreignBundles`.
8. **A joiner without an agent id is heard too**, for the acks only.
9. **Bundles go before the snapshots, for all joiners at once, not joiner by joiner.** See "Order of sends".

### Wire format of `k_inputs`

`u8 type | ack unit | varint snapshot_ack | varint c | c bytes controls | action part`

- Ack unit: `appendReliableAck`, that is `u32 epoch LE | varint ack | varint received_mask`; 6 to 19 bytes.
- `snapshot_ack`: 0 for none, else 1 + the tick as a count of `k_physics_tick_ns`; 1 to 6 bytes.
- The rest as today. The action part stays last, because it runs to the end.

Together 9 bytes in a 30 s run and 11 from about three minutes on.

**Size limit.** `encodeInputs` counts the acks before it adds runs of actions, so the rule stays: at most `k_max_whole_payload_bytes`, except when the first run alone does not fit. Acks and 8 controls take at most 1 + 25 + 1 + 2 + 241 bytes, so 900 bytes are left for actions in the worst case. Actions that do not fit wait for the next datagram, as today.

### The client loop

`session/client_session.cpp`, `runClientThread`:
- `rememberComplete()` stays; its result is no longer sent.
- The drain behind the receive block goes away.
- In the branch without a `client`, before `continue`: drain as today, only while `!awaitsReliableRestart(joiner_link)`.
- With inputs to send:
  ```cpp
  UplinkAcks const acks{.reliable = reliable.takeAck(reliable_now_ticks),
                        .snapshot_tick_ns = snapshot_intake.newestRemembered()};
  link.send(encodeInputs(controls, outbox.held(), joiner_link.map_generation, acks));
  ```
  Then the existing drain. `takeAck` has settled the debt, so it returns only bundles with entries. With an empty `input_history` nothing is taken, and the drain returns the bare ack.
- Right behind the declaration of `snapshot_intake`: `snapshot_intake.setMapGeneration(joiner_link.map_generation);`.
- In an outage nothing is sent but Hellos, as today.

The ack leaves after the prediction of the loop instead of before it: a millisecond or less later, and the host reads its socket once per tick.

The stress client gets the same lines in `State::k_playing`. Its other states go on as before with the drain at the end of the loop, and send no snapshot ack.

**The cases, one by one:**

| Case | What happens |
|---|---|
| First inputs after the join | epoch = the stream's, `ack` as received, no snapshot tick until the first complete one, also on a server that has changed its map before |
| Retransmitted Hello, same nonce | the host forgets the sent ticks; the client's repeated old tick is in no list and is ignored until a new snapshot is complete |
| Reconnect | no inputs while the link is down. The host restarts the stream at the Hello; inputs still on their way carry the old epoch: dropped. The Welcome resets the client's stream and clears the intake |
| Map change | the host clears the sent ticks; inputs of the old generation still ack the reliable stream, their snapshot tick is ignored. `setMapGeneration` clears the client's tick |
| Map wait | no `client`, so bare acks; none after the re-Hello |
| Switch to delayed and back | the intake is cleared, so no tick is named; the host's `turnLive` clears its list |
| Local play with simulated ping | default acks, not read |

### The host

`handleDatagram`, `k_inputs`, in this order:
1. Decode, for every admitted joiner. A throw drops the whole datagram, as today.
2. `joiner->reliable.onAck(message.acks.reliable)`.
3. With the host's map generation and a snapshot tick: the body of today's `k_snapshot_ack` case, moved into a private `noteSnapshotAck(Joiner&, std::int64_t tick_ns, bool feeds_rtt)`.
4. Without an agent id: done.
5. Slack sample, controls, actions, unchanged.

**Step 3 must come before step 5:** the blind window of an action reads `last_acked_ns`, and today's order on the wire is ack first.

The held round-trip sample of step 2 is fed by `drainAck` at the end of the same `poll()`, as for a bundle. A repeated ack unit does little harm there: a seq still unacked after the timeout goes out again, and then Karn's rule takes no sample.

**The round-trip sample of a snapshot.** Today a lost snapshot ack is never repeated, so it gives no sample. A repeated one would give a sample too long by the gap. After a stall of 50 ticks in both directions the client still names the old tick: from srtt 7 and rttvar 1, one sample of 57 lifts the resend timeout from 11 to 67 ticks, and one of 100 lifts it to its cap, just when lost events must go out again. Therefore:
- The first `k_inputs` that names a sent tick judges it and sets `rtt_sampled`, whether it feeds a sample or not.
- It feeds one (`feeds_rtt`) only when the joiner's previous `k_inputs` was taken at most 2 host ticks earlier. The sample is then too long by about one tick at worst. Two and not one, because jitter alone leaves single ticks empty.
- The time of the previous one is a new `std::optional<std::int64_t> last_inputs_tick` in `Joiner`: the coming tick (`m_ticks_since_start + 1`), set by every `k_inputs` that decodes, after the judgement. Not `ticks_without_traffic`: a ping leaves before the inputs of its loop and would hide the gap.

Until it goes, the `k_snapshot_ack` case passes `feeds_rtt` true.

### Order of sends

On a snapshot tick every bundle waits behind the snapshots of all joiners, in the router of a home line. Snapshots of one tick: 32 x (595 + 28) bytes = 19.9 KB. Bundles: 32 x (100 bytes of events + about 12 of bundle + 28) = 4.5 KB.

| Uplink | Events wait today | Joiner by joiner | Bundles first | Snapshots then wait |
|---|---|---|---|---|
| 20 Mbit/s | 8.0 ms | 0 to 8, 4 on average | 0 | 1.8 ms |
| 40 Mbit/s | 4.0 ms | 2 on average | 0 | 0.9 ms |
| 1 Gbit/s | 0.16 ms | 0.08 | 0 | 0.04 ms |

So bundles first gives every joiner the whole gain, for the same amount of code. It concerns every fifth tick only, so on average an event comes 1.6 ms earlier at 20 Mbit/s. What the player gets is a steadier stream, not a visibly faster one. The numbers are computed; the harness has no line speed.

It is safe:
- The client applies a snapshot only after it has dispatched the whole batch, and jitter already brings both orders.
- After a map change the reliable Welcome now leaves before the first snapshot of the new map; a client ignores snapshots whose generation it does not know yet.
- What is queued later in the tick (held spawn requests, a switch to live, owed restates, round listings) goes out with the drain at the end, which stays. So a raw Welcome still comes before the lines queued behind it.
- Delayed joiners are left out of the early drain: their batches are queued later.

Code: a private `bool drainReliable(Joiner&)` sends `drainOutgoing(m_ticks_since_start)` and says whether it sent something. The final loop uses it. In the `cadence_tick` branch, before `makeSharedSnapshot`, a loop calls it for every joiner that is not delayed, under the same `catch` with `countSendFailure`.

Each of the two drains has its own cap of 16 resends (`max_resends_per_drain`). So a joiner with more than 16 lost seqs can get 32 on a snapshot tick, 96 instead of 80 in five ticks. Accepted: no seq goes out twice in a tick, and the backlog ends sooner.

A joiner whose reliable sends alone throw is released one tick later than today, since the snapshot that follows resets its count. Accepted.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_uplink_acks_max_bytes` | 25 | `net/messages.hpp` | `k_reliable_ack_max_bytes` (19) + 6, the varint of at most 2^63 / 10^7 + 1 |
| `MessageType::k_beam_hit` | 8 | `net/messages.hpp` | the enum rule: the highest value moves into the freed one |

### Public API sketch

`src/unbound/net/reliable_ack.{hpp,cpp}` (new): `k_reliable_ack_mask_bits`, `ReliableAck`, `k_reliable_ack_max_bytes`, `appendReliableAck`, `readReliableAck`, moved unchanged out of `reliable_bundle.{hpp,cpp}`. `reliable_bundle.hpp` includes the new header, so no user changes.

`src/unbound/net/reliable_stream.hpp`:

```cpp
    /// \brief Takes the peer's ack unit from outside a bundle (a k_inputs datagram carries one).
    /// \detail Does what onBundle does with a bundle's ack unit, and nothing else: a unit whose
    ///   epoch differs from epoch() changes nothing and counts in foreignBundles(); any other
    ///   retires seqs, resets the backoff shift, and may hold a round-trip sample for the next
    ///   clocked call. Never makes an ack due and delivers nothing. The same unit twice, or an
    ///   older one, does no harm. Defined for every value of the fields.
    void onAck(ReliableAck const& unit);

    /// \brief This end's ack unit, for a datagram that is no bundle; the owed ack counts as sent.
    /// \pre As drainOutgoing's for `now_ticks`.
    /// \detail Feeds a held round-trip sample as drainAck does. Returns the unit every bundle
    ///   carries (epoch, deliveredSeq, mask), whether an ack was owed or not, and clears the debt:
    ///   until a further bundle with entries arrives, drainOutgoing returns no bundle without
    ///   entries and drainAck returns nullopt. Sends no payload copy.
    [[nodiscard]] ReliableAck takeAck(std::int64_t now_ticks);
```
`foreignBundles()`: "Bundles and ack units (onAck) dropped for another epoch".

`src/unbound/net/snapshot_intake.hpp`:

```cpp
    /// \brief The newest tick rememberComplete() returned since construction, the last clear() or
    ///   the last change of the map generation; nullopt when there is none. The tick to ack.
    /// \detail Never falls between two of these events.
    [[nodiscard]] std::optional<std::int64_t> newestRemembered() const;
```

`src/unbound/net/messages.hpp`:

```cpp
/// \brief What a k_inputs datagram confirms to the host.
struct UplinkAcks {
    /// \brief The ack unit of the client's reliable stream (ReliableStream::takeAck).
    ReliableAck reliable;
    /// \brief The newest snapshot tick, in ns, the client holds as a baseline
    ///   (SnapshotIntake::newestRemembered), of the datagram's map generation; empty: none.
    std::optional<std::int64_t> snapshot_tick_ns;
    bool operator==(UplinkAcks const&) const = default;
};

/// \brief The most bytes the acks take in a k_inputs datagram.
inline constexpr std::size_t k_uplink_acks_max_bytes = k_reliable_ack_max_bytes + 6;

    // InputsMessage, new last field:
    UplinkAcks acks;

/// \brief A k_inputs datagram: the type byte, appendReliableAck(acks.reliable), `varint s` (0
///   without acks.snapshot_tick_ns, else 1 + its count of k_physics_tick_ns), `varint c`, c bytes
///   of encodeControlsBatch(controls) (the client's recent stamped controls, oldest first), then
///   encodeActionsBatch(carried, map_generation).
/// \pre (as today) and: acks.snapshot_tick_ns, when set, is a non-negative whole multiple of
///   k_physics_tick_ns.
/// \detail (as today; the acks count towards the datagram's size) Defaults: no actions, generation
///   0, a zero ack unit and no snapshot tick. `controls` may be empty: such a datagram only
///   carries acks and actions.
std::vector<std::byte> encodeInputs(std::vector<PlayerControls> const& controls,
                                    std::span<AgentAction const> actions = {},
                                    std::uint32_t map_generation = 0, UplinkAcks const& acks = {});

/// \brief Decodes a whole k_inputs datagram.
/// \detail For every input meeting encodeInputs' precondition, `acks` comes back equal.
/// \throws std::runtime_error (as today) and: whatever readReliableAck rejects; a malformed `s`; an
///   `s` above 1 + INT64_MAX / k_physics_tick_ns.
[[nodiscard]] InputsMessage decodeInputsMessage(std::vector<std::byte> const& datagram);
```

Removed: `encodeSnapshotAck`, `decodeSnapshotAck`, `MessageType::k_snapshot_ack`.

`GameHost`, class Doxygen:
- `k_inputs`: "decodeInputsMessage of the whole datagram (a throw drops it), for every joiner. First its acks: `acks.reliable` goes to the joiner's stream (ReliableStream::onAck); `acks.snapshot_tick_ns` is judged by the "Delta rule" when the message's map_generation is the host's, before any action of the datagram. Then, with an agent id, ..." (as today).
- "Delta rule": "an ack (`UplinkAcks::snapshot_tick_ns`) counts only when its datagram names the host's map generation, its tick is one of the last 64 ..." (as today).
- New entry "Order": "on a cadence tick every bundle that carries this tick's events leaves before the first snapshot part of any joiner. Reliable messages queued later in the tick leave at its end. ReliableStreamConfig::max_resends_per_drain holds for each of the two sends."
- `poll()`: "k_snapshot_ack ..." becomes "a k_inputs that confirms a snapshot tick may feed the joiner's reliable stream one round-trip sample (see joinerRtts())".
- `joinerRtts()`, first source: "the first k_inputs that names a tick this joiner was sent, when the joiner's previous k_inputs was taken at most 2 host ticks before it: the host ticks from that snapshot's send to the poll that took it. After a longer gap the tick feeds nothing, then or later: datagrams that named it earlier may have been lost. A further k_inputs naming the same tick, or one naming a tick never sent to it, feeds nothing;"

`TrafficTally` (`tests/stress/traffic_tally.hpp`):

```cpp
    /// Every message the client put on its socket (lost ones not among them), by its first byte;
    /// bytes without the transport's token.
    std::array<MessageTally, 256> sent_by_type{};
```
`merge` adds it. The harness prints it with `printTypeTable("Sent payload by type (all clients):", ...)`, and under it `Uplink datagrams per client and second: %.1f` (all messages / clients / duration). `messageTypeName` learns `inputs`, `ping`, `hello`, `player_info`, `spawn_request` and, for the baseline, `snapshot_ack`.

### Blast radius

`bazel query` was not allowed while this plan was written. The coder runs `bazel query 'rdeps(//..., <target>)' | wc -l` for each row before the first build and puts the numbers into the first commit message. They do not change the plan. Counts by `grep`:

| Header | Files that include it | BUILD lines | Step |
|---|---|---|---|
| `net/messages.hpp` | 154 | 119 | 4 and 7 |
| `net/reliable_stream.hpp` | 56 | 49 | 3 |
| `net/reliable_bundle.hpp` | 18 | 12 | 2 |
| `net/snapshot_intake.hpp` | 8 | 6 | 3 |
| `server/game_host.hpp` | 77 | 76 | 5 and 8 |

New target `//src/unbound/net:reliable_ack` (dep `//src/unbound/sync:varint`). `net:messages` gains it and `//unbound/kinematics:tuning`; the edge `net -> kinematics` is in `scripts/dependency_rules.txt` since NR-7. `net:reliable_bundle` and `net:reliable_stream` gain `:reliable_ack`. No new package edge.

Size: 15 source files (2 new) and one BUILD file in `net`, `server`, `session` and `tests/stress`, a mechanical edit in 15 test files; about 120 coder turns. Over the file limit, because a format needs its writer, its reader and the stress client. If the coder runs long, steps 1 to 7 merge alone and step 8 follows.

### Derived data

- Wire format: changes. The game version is cut once, at the branch end.
- Snapshot version, kernel hashes, replay format, recordings, hold tables, maps: untouched.
- `k_beam_hit` changes its number; it is never recorded.

## Acceptance criteria

1. In a loop of the joined client that sends `k_inputs`, no `k_reliable` without entries is sent; the stress client the same while it plays.
2. No code sends or names `k_snapshot_ack`; the values of `MessageType` are dense, and no value other than `k_beam_hit`'s moved.
3. Every `k_inputs` of the joined client carries its stream's current ack unit and `SnapshotIntake::newestRemembered()`.
4. The host applies the acks of a joiner without an agent id, and nothing else of its `k_inputs`.
5. In `handleDatagram` the snapshot ack is applied before the actions of the same datagram.
6. A snapshot tick of another map generation, and an ack unit of another epoch, change nothing at the host.
7. A client that waits for a map still acks reliable bundles; after its re-Hello and in an outage it sends no ack.
8. On a cadence tick each live joiner's event batches are sent before the first `k_snapshot_part` of any joiner.
9. A `k_inputs` taken more than 2 host ticks after the joiner's previous one feeds no snapshot round-trip sample, and the tick it names feeds none later.
10. The client's intake holds the generation of the handshake's Welcome before the first pass of the main loop.
11. The runs of step 9 meet the rule there; both sets of lines stand in the message of the last commit.
12. `src/unbound/physics`, `src/unbound/sync`, `unbound/` and `net/udp_channel.*` are not in the diff.

## Test contract

Do not test: the number 8 of `k_beam_hit`, private members, how many bytes a real datagram has, timing within a tick.

**1. `encodeInputs` / `decodeInputsMessage`** (`net/messages_test`)
- Round trip of the acks: default; epoch 0 and UINT32_MAX; ack 0, 127, 128 and UINT64_MAX; mask 0, 1 and all ones; no snapshot tick, tick 0, one tick, the largest whole tick below INT64_MAX. No tick and tick 0 are told apart.
- With and without controls, with and without actions; the other fields as before.
- Size: the acks take at most `k_uplink_acks_max_bytes`; with more runs than fit, the datagram stays within `k_max_whole_payload_bytes` with the largest acks too, and the carried actions are a prefix of whole runs.
- Hostile: every proper prefix of a valid datagram throws; a mask above 32 bits; an overlong varint in ack, mask and `s`; `s` = 2 + INT64_MAX / `k_physics_tick_ns` and UINT64_MAX; bytes behind the last action. All throw.
- Tests that pin byte positions of the old layout move with it. `SnapshotAckRoundTrip` goes.

**2. `ReliableStream`** (`net/reliable_stream_test`)
- `onAck(u)` leaves the same state as `onBundle` of a bare bundle with `u`: `unackedCount`, `outboxRoom`, `oldestUnackedFirstSent`, `rttEstimate` after the next clocked call, and what `drainOutgoing` sends next. For a cumulative ack, a mask, both, an older unit, the same unit twice.
- `onAck` never makes an ack due.
- Foreign epoch: nothing changes but `foreignBundles`.
- Hostile: ack UINT64_MAX with every mask bit; an ack above the newest seq; a mask bit for a seq never sent: as documented for `onBundle`, no crash.
- `takeAck` with an ack owed: the unit a bundle would carry; afterwards `drainAck` is empty and `drainOutgoing` returns only bundles with entries. Without one owed: the same unit. After a further bundle with entries an ack is owed again. A queued payload is still sent by `drainOutgoing`.
- `takeAck` feeds a held sample exactly once.

**3. `SnapshotIntake::newestRemembered`**: empty at first; the highest of several ticks remembered in one call; unchanged by an incomplete tick; empty after `clear()` and after a new generation, kept for the same generation.

**4. `GameHost`** (loopback)
- A snapshot tick in `k_inputs` makes the next snapshot name it as base: for a joiner with a body, without one, and for one that sends no controls.
- Not counted: a tick never sent, a tick of another generation (also when the new map has sent the same tick number), a lower one after a higher one, the tick again after a repeated Hello.
- `joinerRtts()`, for a joiner whose reliable acks retire nothing, so that only snapshots feed it:
  - one sample per sent tick, however often it is named;
  - with a `k_inputs` every tick or every second tick that names the newest tick: an estimate; with one every third tick: none;
  - a tick first named after a longer gap gives none when it is named again in the next tick;
  - a tick never sent, named in several ticks in a row: none.
- A joiner sends `k_inputs` with both acks every tick; then for 50 ticks nothing passes in either direction. 20 ticks after the end, srtt is within 2 ticks of its value before.
- The reliable ack in `k_inputs` retires payloads: a joiner that sends only `k_inputs` is not released as stuck, and gets each payload once on a clean link.
- After a Hello with a new nonce, a late `k_inputs` with the old epoch retires nothing of the new stream.
- An action and the snapshot tick in one datagram: the blind window counts from that tick (the same verdict as with the ack one datagram earlier).
- Hostile, each followed by a normal datagram that still works: every prefix of a valid `k_inputs`, one with random bytes in the ack part, one from a peer that never sent a Hello, 1000 copies of one datagram in one `poll`.
- Order: with three live joiners, an event on a cadence tick and a recording `Channel` around the link: the last bundle with a `k_game_events` payload comes before the first `k_snapshot_part`. Each payload is sent once in that tick. A line queued by a held spawn request that is applied in this tick still comes after its raw Welcome. A delayed joiner gets its batches as before.
- Tests that said "k_snapshot_ack" send `encodeInputs({}, {}, generation, {.snapshot_tick_ns = tick})`.

**5. The joined client on its real thread** (`session/client_session_test`), against a `GameHost` behind a `Channel` that counts by type: from the first body on, over 200 host ticks with firing bots, no `k_reliable` without entries arrives, each `k_inputs` carries the epoch of the Welcome, and its snapshot tick never falls. After a map change the tick starts again under the new generation. A client that joins a host whose map was changed before the join, and never spawns, names a rising snapshot tick. After the host is silent for longer than the client's timeout and answers again, inputs carry the new epoch and the snapshots become deltas again.

**6. The stress client** (`tests/stress/stress_test`): `sent_by_type` counts `k_inputs`, and `merge` adds it.

**Smoke scenario:** the first case of contract 5, with a chat line sent by the client during the 200 ticks: it arrives once, and the bundle that carries it is the only kind of `k_reliable` the host sees.

## Playtest steps

None. Every statement above is a test or a harness number. No existing step is superseded.

## Sequencing

Not in parallel with a piece that touches `game_host.cpp`, `client_session.cpp` or `net/`. Every step builds. From step 4 until the tester has worked, tests in `messages_test` that pin the old layout of `k_inputs` fail; no other test should.

1. **Count the uplink.** `sent_by_type` (counted in `StressClient::flushUp`), `merge`, the table and the line of the harness. Commit. Then the baseline, when the orchestrator says the machine is free, 4 jobs at most:
   ```sh
   bazel build //tests/stress:stress_harness //maps:ubd_drop
   run() { bazel-bin/tests/stress/stress_harness --map "$PWD/bazel-bin/maps/ubd_drop.map.ubd" --clients "$1" --duration 30 --port 7941 --ping "$2" --jitter "$3" --loss "$4"; }
   run 32 60 5 0; run 32 60 5 0; run 32 60 5 0; run 12 60 5 3; run 12 120 10 3
   ```
   About 3 minutes. Take medians of the three.
   - Sanity, all at 32 clients: `in` per client over t >= 300 is 8.8 KB/s within 5 % (NR-11 adds nothing to a run without railguns); `snapshot_ack` messages are within 2 % of `Snapshot gaps: applied`; `inputs` are within 3 % of the total behind `late_inputs`; datagrams per client and second lie between 185 and 216. If one fails, the counter or the setup is wrong: stop and report.
2. **`net/reliable_ack`**, moved out of `reliable_bundle`, with its target.
3. **`onAck` and `takeAck`**; `onBundle` uses `onAck`'s code after its own epoch check. **`newestRemembered`**.
4. **`k_inputs`**: `UplinkAcks`, encoder, decoder. Nobody fills or reads the acks yet.
5. **The host** reads them, with the rule for the round-trip sample. It still takes `k_snapshot_ack`.
6. First, as a commit of its own, the line that gives the intake its generation. Then **the clients** send the acks: `client_session.cpp`, then `stress_client.cpp`. Class and function comments that describe the old sends.
7. **Retire `k_snapshot_ack`**: enum, codec, host case, `k_beam_hit` to 8. The 15 test files that call `encodeSnapshotAck` must compile: replace the call by `encodeInputs({}, {}, <generation>, {.snapshot_tick_ns = <tick>})` with the generation the test's host is on, and by `encodePing(10)` in `snapshot_baselines_test.cc`, which only wants another type. Nothing else in the tests, except:
   - `game_host_rtt_test.cc`: `RttRig::speak` acks only when a snapshot is complete, every fifth tick, and that feeds no sample any more. While it is not muted and `acks_snapshots` is set, it sends one `encodeInputs` every tick with the newest complete tick, or with none yet, as the client does. The bogus tick 987'654'321'987 is no whole tick and becomes 987'650'000'000.
   - `snapshot_delta_test.cc`, "an ack from before the change": the host's new generation, so that the test still checks the list of sent ticks. Contract 4 has the case of the old generation.
   - Any other test that goes red because its joiner no longer has a round-trip estimate: the same change as in `RttRig`, never a changed expectation. Name it in the commit message.
8. **The order of sends**: `drainReliable`, the early loop, the class Doxygen.
9. **Measure**: the commands of step 1 again.

   | Outcome | Then |
   |---|---|
   | At 32 clients: at most 106 datagrams per client and second (expected 100 to 103), `in` per client lower by at least 0.6 KB/s (expected 0.95), `out` within 3 % of the baseline, `refused=0 events_shed=0`, entries/seq at most 0.01 above the baseline. At 12 clients with loss: entries/seq at most 0.03 above | done |
   | More datagrams | the table names the type. `reliable`: the bare ack still goes out in a loop with inputs; a bug, fix it |
   | `in` falls by less, datagrams are right | the acks are longer than planned: check `s` and the mask; report the sizes, do not tune |
   | `out` higher, mean of `part_delta` higher | the base is older than before: the snapshot ack is not counted; fix it. `part_empty_base` may rise from 64 to about 160 messages: the stress client no longer acks before it plays |
   | entries/seq higher without loss | the ack leaves a loop later than before; fix it |
   | entries/seq higher only with loss, by more than 0.03 | run that line three times on both builds and compare medians; still higher: report, do not change a constant |

   The average tick may fall by a few hundredths of a ms. It is reported, not judged: one run varies by 0.03.

For the orchestrator at the merge:
- `docs/status/network.md`: the bullet on inputs (acks in `k_inputs`, no `k_snapshot_ack`), on snapshots ("remember and ack every tick" becomes "name the newest complete tick in every `k_inputs`"), the order of a cadence tick, and when a snapshot gives a round-trip sample. `docs/MAP.md`: `net/reliable_ack.hpp`.
- Runway: a row for `PLAN-net-datagram-tag.md`, which needs this one. The leftover about the stress client's join stays.

## Follow-ups

- **A snapshot part and the tick's bundle in one datagram.** They fit: 595 + 112 of 1192 bytes on average. Saves 20 datagrams and 0.56 KB/s of headers per client. It needs a carrier message for both and touches every reader of the two. Measure the Pi 5 first.
- The ack flush at the end of `GameHost::poll` fires now only after a client's payload. It can go if the ack of a chat line may wait for the end of the tick.
- `recvmmsg` (C4): there is half as much left to gain now.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan, except `k_beam_hit`, which comes from NR-11's plan.
- [ ] How often a client owes a bare ack (90 of 100 loops) is estimated; the harness does not count it today. Step 1 measures it first.
- [ ] The gain of the send order is computed from sizes, not measured: no tool here has a limited line.
- [x] Playtest steps: none. No playtest or issue ids used; no "with tests" in coder steps.
- [x] No new dependency edge between packages; no include cycle (`reliable_ack` is a leaf).
- [ ] Blast radius: direct dependents counted, transitive counts missing (no Bazel during planning; the coder adds them). Above the file limit, with the reason and a place to cut.
- [x] Simulation invariants hold: no kernel code is touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
