# PLAN-wire-transport-a: reliable bundles with a piggybacked ack, and chunked large payloads

Status: ready
Pair: high (the reliable stream carries every one-shot message of the game; its delivery, ack, Karn and resend rules are rewritten under one datagram per call, and a slip loses or repeats messages silently)
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §2 row `wire-bump` (transport half) and §3 (S3, S5 A need the bundles); docs/reports/2026-12-10-netcode-16v16-audit.md findings #27 (one datagram per payload, 45 B overhead for a 10 B hit confirm), #36 (the match summary is one 41 KB reliable message that fragments), plan A step 2.
Concept sources: guidance/unbound - netcode.csv row `(user),local filter gets updated continuously with local input and as often as possible by server data` (cheaper reliable traffic is what lets S5 A flush events every tick). No deviation or under-playtest file touches it.
Depends on: `PLAN-timing-visibility-a.md` and `PLAN-timing-visibility-b.md` merged (file order only: this part shares `game_host.cpp` with them and needs none of their API). Series order: timing-visibility-a, timing-visibility-b, wire-snapshot-a (any time before wire-snapshot-b), wire-transport-a (this part), `PLAN-wire-transport-b.md` (connection nonce, stream epoch, leave), `PLAN-wire-transport-c.md` (varint part header and its extension rule, row batches for stats), `PLAN-wire-transport-d.md` (roster and spawn-marker batches, varint match state and match events), wire-snapshot-b, actions-in-inputs-a, -b, -c, `PLAN-wire-renumber.md` (the last net-layout change), lead-shedding. One plan builds at a time; no playtest build is handed out until the series has merged.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every reliable payload is its own datagram today, and every ack is one more: a 10 B hit confirm costs a 9 B envelope, the 8 B transport token and the IP/UDP header, and at 100-150 ms an engaged client gets 150-400 reliable datagrams a second (audit #27). A match summary at 64 rows is one 41 KB payload that `UdpChannel` cuts into 36 fragments; one lost fragment resends all 41 KB. This part puts every payload copy a stream sends in one call into as few datagrams as fit (a bundle), carries the cumulative ack inside every bundle, and cuts a payload larger than one bundle into chunks that are resent one by one. It is lossless: the same copies go out at the same ticks as today, only packed. It is the substrate for S5 A (fire and blast events every tick, `PLAN-actions-in-inputs-a.md` to `-c.md`; feels-local report S5 "go", after `wire-bump`): per-tick reliable events stay cheap only when many payloads share a datagram.

## Scope

- In:
  - New leaf `src/unbound/net/reliable_bundle.{hpp,cpp}` (target `//src/unbound/net:reliable_bundle`): the `k_reliable` bundle layout, its codec, the epoch peek and the overhead constants.
  - `ReliableStream` (`net/reliable_stream`) on bundles: packing in `drainOutgoing`, the ack inside every bundle, a count-0 bundle as the bare ack, chunking in `send`, reassembly on receipt, a stream epoch field (always 0 in this part; part b sets it) with foreign-epoch bundles dropped, `chunkCount`, `foreignBundles`.
  - `k_reliable_ack` (type 22) retired; the old envelope codecs deleted from `net/messages`.
  - `net/game_events.hpp`: the live batch cap from the bundle overhead.
  - `GameHost::restateLostState`: the room it waits for covers the owed summaries' chunks.
  - Stress tally: entries and sequence numbers in place of envelopes.
- Out (non-goals and follow-ups):
  - Setting the epoch from a Hello nonce, the leave message: part b.
  - Varint part header, stats batches: part c.
  - Actions in `k_inputs`, per-tick event flush, the slack field: `PLAN-actions-in-inputs-a.md` to `-c.md`.
  - Selective acks, an unordered lane (S8 postponed), any change to the resend rules 1-4, their timing or the RTO.
  - Piggybacking the reliable ack on `k_inputs` or snapshot parts.
  - Chunking anything outside the reliable stream (the raw Welcome, snapshot part 0: audit #33, out of this series; the orchestrator files it as an issue).

## Current state

- `src/unbound/net/messages.hpp:71-72`: `k_reliable = 21` ("sequenced envelope around an inner datagram"), `k_reliable_ack = 22`; `:103` `k_unassigned_message_types = {9, 17, 19, 20}`; `:770-790` `ReliableEnvelope`, `k_reliable_envelope_header_bytes = 9`, `encodeReliable`/`decodeReliable`/`encodeReliableAck`/`decodeReliableAck`. `messages.cpp:1379-1402`: envelope = type, u64 seq LE, inner; ack = `encodeStamped(k_reliable_ack, seq)`.
- `src/unbound/net/reliable_stream.hpp:57-94` `ReliableStreamConfig` (RTO knobs, `early_resend_offsets`, `max_outbox` 1024, `receive_window`, `max_reorder_bytes`, `max_resends_per_drain` 16, `ride_along_expired`); `:107-283` `ReliableStream`. `reliable_stream.cpp:98-168` `drainOutgoing`: per unacked payload at most one datagram by rules 1-4, each `encodeReliable(seq, payload)`, then `encodeReliableAck(m_delivered_seq)` when `m_ack_due`; `:170-175` `drainAck`; `:25-50` `onReliable` sets `m_ack_due` on every envelope, buffers in window and under the byte cap, delivers in order; `:52-68` `onReliableAck` retires, resets the backoff, holds a Karn sample, sets `m_ack_untimed`; `:70-85` `unwrap` routes `k_reliable`/`k_reliable_ack`.
- Production callers iterate `drainOutgoing`'s datagrams and send each: `src/unbound/server/game_host.cpp:2402-2411` (tick), `:942-947` (`sendKickRefusal`, three copies of each), `:1857-1866` (`poll` sends `drainAck`); `src/unbound/session/client_session.cpp:1065-1069`, `:1333-1335`; `tests/stress/stress_client.cpp:212-214`, `:410-412`. Unwrap: `game_host.cpp:1838`, `client_session.cpp:665`, `stress_client.cpp:365`. Switch cases naming `k_reliable_ack`: `game_host.cpp:1811-1813`, `tests/stress/stress_harness.cpp:93-94`.
- `src/unbound/net/fragment.hpp:16-21`: `k_max_datagram_bytes = 1200`, `k_transport_trailer_bytes = 8`, `k_max_whole_payload_bytes = 1192`; `k_fragment_chunk_bytes = 1185`, `k_max_fragments = 64`, `k_max_message_bytes = 75 840`.
- `src/unbound/net/game_events.hpp:98-117`: `k_game_events_per_datagram = (k_max_whole_payload_bytes - k_reliable_envelope_header_bytes - k_game_events_header_bytes) / k_max_game_event_wire_bytes` = (1192 - 9 - 6) / 92 = 12; `k_live_game_events_max_bytes = 1192 - 9 = 1183`, used by `game_host.cpp:2318`.
- `src/unbound/server/game_host.cpp:1326-1356` `restateLostState`: waits for `outboxRoom() >= k_reliable_restate_room` (16, `game_host.hpp:66`), then sends owed loadouts, team, summaries (stopping at a refusal) and the hiccup line. `:2219-2223`: a summary is sent with one `reliable.send` and owed when refused. The summary is about 41 KB at 64 rows (audit #36).
- Stress tally: `tests/stress/traffic_tally.hpp:38-60` (`by_type`, `inner_by_type`), `stress_client.cpp:357-372` (counts inner payloads of `k_reliable`), `stress_harness.cpp:208-217` (prints `envelopes/message`; merged adaptive resend measured 1.00 at 60/100/150 ms, 1.14 at 5 % loss, `docs/status/network.md` line 8).
- STATUS: `docs/status/network.md` line 8 (reliable stream). No issue file covers #27.

## Design

Modules: `net` (new `reliable_bundle`, `reliable_stream`, `game_events.hpp`, `messages`, `BUILD.bazel`), `server` (`game_host.cpp` restate room and one switch case, `game_host.hpp` doc), `tests/stress`. New BUILD edges, all inside `net` or already allowed (`net -> sync`): `:reliable_bundle` -> `:messages`, `:fragment`, `//src/unbound/sync:varint`; `:reliable_stream` -> `:reliable_bundle`; `:game_events` -> `:reliable_bundle`. No include cycle: `reliable_bundle.hpp` includes `messages.hpp` (for `MessageType`) and `fragment.hpp`, neither includes it back.

### Bundle layout (`k_reliable`, type 21, both directions)

```
u8 type (21) | u32 epoch LE | varint ack | varint count | count x entry
entry := varint seq_field | varint (len << 1 | more) | len bytes
```
- `ack`: the sender's highest contiguous delivered seq (0 before any). Every bundle carries it.
- `seq_field`: the first entry's seq (at least 1); every later entry's seq minus the previous entry's (at least 1, so seqs strictly increase within a bundle).
- `more` = 1: this entry is a chunk and the payload continues in seq + 1.
- Varints are unsigned LEB128 (`sync/varint.hpp`). Bytes after the last entry are an error.
- Overhead bounds (`reliable_bundle.hpp`, stated as derivations, never re-typed elsewhere): header at most `k_reliable_bundle_header_max_bytes = 1 + 4 + k_max_varint_bytes + 2` = 17 (count below 2^14); entry overhead at most `k_reliable_entry_overhead_max_bytes = k_max_varint_bytes + 2` = 12 (len at most 8191); one payload in a bundle of its own costs at most `k_reliable_single_payload_overhead_bytes = 17 + 12 = 29`. `k_reliable_chunk_bytes = k_max_whole_payload_bytes - k_reliable_single_payload_overhead_bytes` = 1163: the largest payload or chunk a default bundle carries alone.

### Stream rules

- Which copies go out in a clocked call: rules 1-4 of `drainOutgoing`, unchanged, now per unacked *entry* (a payload or one chunk of it). Every count of the old contract that was "per datagram" is "per copy": a copy is one entry in one bundle; `sends`, `last_sent_tick`, Karn's rule, the early schedule, the fast retransmit, `max_resends_per_drain` and the ride-along rule all count copies.
- Packing: the call's copies, in seq order, fill bundles greedily: a copy joins the open bundle when the bundle's exact encoded size with it stays at most `max_bundle_bytes` (new config field, default `k_max_whole_payload_bytes`); otherwise it opens the next bundle. Every bundle carries `epoch()` and `deliveredSeq()` as its ack. A call that sends at least one bundle clears an owed ack; a call with an owed ack and no copy returns exactly one bundle with no entries. So a stream never sends a datagram whose only job is an ack while it sends a payload in the same call.
- Chunking in `send`: a payload of `s` bytes takes `n = max(1, ceil(s / chunk))` consecutive seqs, `chunk = max_bundle_bytes - k_reliable_single_payload_overhead_bytes`, every chunk but the last flagged `more`. It is refused whole (returns false, counts one in `refusedSends`) when `s > max_payload_bytes` (new config field, default `k_max_message_bytes`, so nothing that `UdpChannel` could carry before becomes unsendable) or when fewer than `n` outbox slots are free. `chunkCount(s)` returns `n`.
- Receiving (`onBundle`, which replaces `onReliable` and `onReliableAck`): a bundle whose epoch differs from `epoch()` is dropped whole: nothing delivered, no ack made due, its ack retires nothing and is not an ack arrival; `foreignBundles()` counts it. Otherwise its ack is applied exactly as `onReliableAck` applied one (retire, backoff reset, Karn hold, ack arrival for the fast-retransmit rule), then each entry exactly as `onReliable` took an envelope (window, reorder byte cap by entry bytes, duplicates), and a bundle with at least one entry makes an ack due. A bundle with no entries never makes an ack due, so two idle peers never ping-pong acks. In-order entries append to a pending payload; an entry without `more` completes it and the whole payload is delivered once. A pending payload that would exceed `max_payload_bytes` is discarded with every later chunk up to and including the next entry without `more` (only a broken or hostile peer sends one); delivery continues after it.
- `reset(epoch)`: as today's `reset()`, plus the pending payload and its discard state, and the stream takes `epoch`. `foreignBundles` and `refusedSends` survive.
- Epoch in this part: every production stream is constructed and reset with epoch 0, so behaviour on the wire equals today's apart from the packing. Part b gives the epoch its meaning.

### Callers

- `unwrap` routes `k_reliable` to `onBundle`; every other type passes through unchanged. A datagram of the retired type 22 is now rejected by `messageType` like any unassigned byte (`k_unassigned_message_types` becomes `{9, 17, 19, 20, 22}`).
- `GameHost`, the joined client and the stress client keep sending every datagram `drainOutgoing`/`drainAck` returns; their code does not change apart from the switch cases naming `k_reliable_ack`.
- `restateLostState` (`game_host.cpp:1326`) waits for `outboxRoom() >= k_reliable_restate_room + sum over owed_summaries of chunkCount(size)`, so a restate that owes a summary never sends the hiccup line while the summary still cannot fit (without it a 36-chunk summary and a room of 16-35 would print the restate line and send the hiccup line every tick).
- `game_events.hpp`: `k_game_events_per_datagram = (k_max_whole_payload_bytes - k_reliable_single_payload_overhead_bytes - k_game_events_header_bytes) / k_max_game_event_wire_bytes` (= 12, unchanged); `k_live_game_events_max_bytes = k_reliable_chunk_bytes` (1163, from 1183), so every live batch travels as one unchunked entry.

### Numbers

| Value | Source |
|---|---|
| 17, 12, 29, 1163 | derived above from `k_max_varint_bytes` (10), `k_max_whole_payload_bytes` (1192) |
| `max_bundle_bytes` default 1192 | `k_max_whole_payload_bytes`: a bundle is never fragmented by `UdpChannel` |
| `max_payload_bytes` default 75 840 | `k_max_message_bytes`: the largest payload `UdpChannel` could carry before |
| a 64-row summary: 36 chunks | audit #36 (about 41 KB) / 1163 |
| typical extra overhead of a second payload in a bundle: 2-5 B (seq delta and length varints) instead of a 9 B envelope, the 8 B token and a 28 B IPv4/UDP header | layout above |

### Public API sketch

`src/unbound/net/reliable_bundle.hpp` (new):

```cpp
/// \brief Bytes a bundle spends before its first entry, at most: type byte, u32 epoch, the ack
///   varint (k_max_varint_bytes) and a count varint of at most 2 bytes (count below 2^14).
inline constexpr std::size_t k_reliable_bundle_header_max_bytes = 1 + 4 + k_max_varint_bytes + 2;
/// \brief Bytes one entry spends besides its payload bytes, at most: the seq varint and a length
///   varint of at most 2 bytes (len at most 8191).
inline constexpr std::size_t k_reliable_entry_overhead_max_bytes = k_max_varint_bytes + 2;
/// \brief The most bytes a bundle holding one entry adds to that entry's payload bytes.
inline constexpr std::size_t k_reliable_single_payload_overhead_bytes =
    k_reliable_bundle_header_max_bytes + k_reliable_entry_overhead_max_bytes;
/// \brief The largest payload (or chunk) a bundle of k_max_whole_payload_bytes carries alone.
inline constexpr std::size_t k_reliable_chunk_bytes =
    k_max_whole_payload_bytes - k_reliable_single_payload_overhead_bytes;

/// \brief One payload copy in a bundle: its seq, whether the payload continues in seq + 1, and
///   its bytes.
struct ReliableEntry {
    std::uint64_t seq = 0;
    bool more = false;
    std::vector<std::byte> bytes;
    bool operator==(ReliableEntry const&) const = default;
};

/// \brief One k_reliable datagram: the sender's stream epoch, its cumulative ack, and the
///   payload copies it carries (possibly none: a bare ack).
struct ReliableBundle {
    std::uint32_t epoch = 0;
    std::uint64_t ack = 0;
    std::vector<ReliableEntry> entries;
    bool operator==(ReliableBundle const&) const = default;
};

/// \brief A complete k_reliable datagram: `u8 type | u32 epoch LE | varint ack | varint count`,
///   then per entry `varint seq_field | varint (len << 1 | more) | len bytes`, where seq_field is
///   the first entry's seq and every later entry's seq minus the previous entry's.
/// \pre Entry seqs strictly increase and the first is at least 1.
/// \detail Its size is at most k_reliable_bundle_header_max_bytes + the sum over entries of
///   (k_reliable_entry_overhead_max_bytes + bytes.size()) whenever there are fewer than 2^14
///   entries of at most 8191 bytes each. decodeReliableBundle(encodeReliableBundle(b)) == b for
///   every b meeting the precondition.
[[nodiscard]] std::vector<std::byte> encodeReliableBundle(ReliableBundle const& bundle);

/// \brief The bundle encodeReliableBundle wrote.
/// \throws std::runtime_error ("net message: ...") on a type byte other than k_reliable, fewer
///   than 5 bytes, a malformed varint (sync/varint.hpp), a first seq of 0, a seq delta of 0, a
///   seq past UINT64_MAX, an entry whose length runs past the datagram, or bytes after the last
///   entry.
[[nodiscard]] ReliableBundle decodeReliableBundle(std::vector<std::byte> const& datagram);

/// \brief The epoch of a k_reliable datagram (bytes 1..4), without decoding the rest.
/// \throws std::runtime_error on a type byte other than k_reliable or fewer than 5 bytes.
[[nodiscard]] std::uint32_t decodeReliableBundleEpoch(std::vector<std::byte> const& datagram);
```

`src/unbound/net/reliable_stream.hpp` (changed declarations; every other member keeps its contract, read "datagram" as "copy" in rules 1-4 and the Karn text):

```cpp
struct ReliableStreamConfig {
    // ... existing fields unchanged, then:
    /// \brief The most bytes one bundle drainOutgoing or drainAck returns takes.
    /// \pre k_reliable_single_payload_overhead_bytes < max_bundle_bytes <=
    ///   k_reliable_single_payload_overhead_bytes + 8191.
    std::size_t max_bundle_bytes = k_max_whole_payload_bytes;
    /// \brief The largest payload send accepts and the largest one onBundle reassembles.
    std::size_t max_payload_bytes = k_max_message_bytes;
};

/// \param epoch The stream epoch every bundle it sends carries and every bundle it accepts must
///   carry.
explicit ReliableStream(ReliableStreamConfig config, std::uint32_t epoch = 0);

/// \brief Queue one payload for reliable, in-order delivery to the peer.
/// \detail The payload takes chunkCount(payload.size()) consecutive seqs; every chunk but the
///   last is flagged `more`, each chunk holds max_bundle_bytes -
///   k_reliable_single_payload_overhead_bytes bytes except the last, which holds the rest (an
///   empty payload is one empty entry). Returns false, queueing nothing and counting one in
///   refusedSends, when payload.size() > max_payload_bytes or outboxRoom() < that count.
bool send(std::vector<std::byte> payload);

/// \brief The seqs a payload of `payload_bytes` takes: max(1, ceil(payload_bytes / chunk)),
///   chunk = max_bundle_bytes - k_reliable_single_payload_overhead_bytes. Pure.
[[nodiscard]] std::size_t chunkCount(std::size_t payload_bytes) const;

/// \brief Ingest one k_reliable datagram; returns the payloads it completed, whole, in send
///   order.
/// \detail A bundle whose epoch differs from epoch() is dropped whole: nothing delivered, no ack
///   made due, its ack retires nothing and is no ack arrival; foreignBundles() counts it.
///   Otherwise, first its ack is applied: it retires every unacked seq up to it; one that
///   retires at least one seq resets the backoff shift at once; when every seq it retires went
///   out exactly once, the first-send tick of the newest one is held for a Karn sample at the
///   next clocked call (a later clean ack before that call replaces it; an ack retiring a
///   resent or never-drained seq holds nothing and leaves an earlier hold in place); every such
///   bundle, retiring or not, is an ack arrival for drainOutgoing's fast-retransmit rule. Then
///   each entry: at or below deliveredSeq a duplicate; more than receive_window past it dropped
///   unbuffered; above deliveredSeq + 1 and pushing the buffered bytes past max_reorder_bytes
///   dropped unbuffered; otherwise buffered. Buffered entries from deliveredSeq + 1 on are taken
///   in order; each appends to the pending payload, and one without `more` completes it, which
///   is returned. A bundle with at least one entry (duplicates included) makes an ack due; one
///   with none never does. A pending payload that would grow past max_payload_bytes is
///   discarded together with every later entry up to and including the next one without
///   `more`; nothing is returned for it.
/// \throws std::runtime_error as decodeReliableBundle; a bundle that throws changes nothing.
[[nodiscard]] std::vector<std::vector<std::byte>> onBundle(std::vector<std::byte> const& datagram);

/// \brief Route one datagram off the Channel: a k_reliable bundle goes to onBundle and the
///   payloads it completes are appended to `out`; every other datagram is appended unchanged.
void unwrap(std::vector<std::byte> datagram, std::vector<std::vector<std::byte>>* out);

/// \brief The bundles to hand to Channel::send this tick.
/// \pre As today's.
/// \detail Which copies go out is rules 1-4 as today, per unacked seq (a chunk is a seq of its
///   own). The copies, in seq order, fill bundles greedily: a copy joins the open bundle when
///   the bundle's encoded size with it stays at most max_bundle_bytes, else it opens the next
///   one. Every bundle carries epoch() and deliveredSeq() as its ack, and the bundles come in
///   seq order of their entries. When an ack is owed it is cleared by the first bundle; when an
///   ack is owed and no copy goes out, the result is exactly one bundle with no entries; with no
///   copy and no owed ack the result is empty. Every bundle is at most max_bundle_bytes.
[[nodiscard]] std::vector<std::vector<std::byte>> drainOutgoing(std::int64_t now_ticks);

/// \brief The owed ack as one bundle with no entries (epoch(), deliveredSeq()), or nullopt
///   when none is owed. Times ingested acks and feeds a held Karn sample as today.
[[nodiscard]] std::optional<std::vector<std::byte>> drainAck(std::int64_t now_ticks);

/// \brief The epoch this stream sends and accepts.
[[nodiscard]] std::uint32_t epoch() const;
/// \brief Bundles onBundle dropped for another epoch, since construction (reset keeps it).
[[nodiscard]] std::uint64_t foreignBundles() const;

/// \brief Drop both halves' state as today's reset() did, plus the pending payload and its
///   discard state, and take `epoch`. refusedSends and foreignBundles survive.
void reset(std::uint32_t epoch = 0);
```

Removed: `ReliableStream::onReliable`, `ReliableStream::onReliableAck`; from `messages.hpp`: `ReliableEnvelope`, `k_reliable_envelope_header_bytes`, `encodeReliable`, `decodeReliable`, `encodeReliableAck`, `decodeReliableAck`, `MessageType::k_reliable_ack`.

`src/unbound/server/game_host.hpp` "Reliable outbox" bullet: "once the joiner's outbox has k_reliable_restate_room free slots plus the chunks (ReliableStream::chunkCount) of every owed summary"; `poll()` doc: "as one bundle with no entries (ReliableStream::drainAck ...)".

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at `3f0aabf`: `//src/unbound/net:messages` 212 (142 of them tests), `//src/unbound/net:reliable_stream` 70, `//src/unbound/net:game_events` 127, `//src/unbound/server:game_host` 64. So `messages.hpp` is edited once, in step 3, deletion only; the feature work sits in the new leaf (no dependents until step 2) and in `reliable_stream.{hpp,cpp}`.
Size: about 14 changed files (2 new), modules `net`, `server` (two small edits), `tests/stress`; the test port is large (`reliable_stream_test.cc` has 60 uses of the removed calls; also `messages_test.cc` 8, `joiner_link_test.cc` 7, `game_events_test.cc` 2, one each in `game_host_resync_test.cc`, `game_host_rtt_test.cc`, `game_host_test.cc`, `client_resend_smoke_test.cc`). Rough coder turns: 110-140. This sits at the size limit and stays one plan: the bundle codec and the stream that uses it change one contract, and the count is driven by the test port, not by production modules (production code in `net`, two small `server` edits and the stress tally); each of the four steps builds and passes alone, and step 1 is a leaf with no dependents.

### Derived data

- Kernel identity hash: unchanged (no sim code).
- `k_snapshot_format_version` (86): unchanged (no world or controls serialization change).
- Replay header and records: unchanged (no recorded message type changes; reliable bundles are never recorded).
- Net message layout: changed (`messages.cpp`): `k_reliable` bundles, type 22 retired. This breaks cross-build play: a build from before this part and one after it both still name 2650B, so the Hello passes, and then neither reads the other's reliable traffic (envelopes against bundles, type 22 unknown): chat, team picks, events and verdicts never arrive. No `k_game_versions` row is cut by this part: no playtest build is handed out until the whole wire series has merged, and the orchestrator cuts one row after `PLAN-wire-renumber.md` (the last net-layout change), per `docs/ORCHESTRATION.md` "Game version cut"; that row also covers what is already on `main` (snapshot format 86 against the row's 85, the shifted verdict reason bytes).
- `docs/status/network.md` line 8 (orchestrator).

## Acceptance criteria

1. `src/unbound/net/reliable_bundle.hpp` declares the four constants as derivations of `k_max_varint_bytes` and `k_max_whole_payload_bytes` (no literal 29 or 1163), `ReliableEntry`, `ReliableBundle` and the three functions of the sketch.
2. `grep -rn 'encodeReliable\b\|decodeReliable\b\|encodeReliableAck\|decodeReliableAck\|ReliableEnvelope\|k_reliable_envelope_header_bytes\|k_reliable_ack\|onReliableAck\|onReliable(' src tests tools` finds nothing.
3. `k_unassigned_message_types` is `{9, 17, 19, 20, 22}`; `MessageType` has no member with value 22.
4. `drainOutgoing` returns only `k_reliable` datagrams, none larger than `max_bundle_bytes`; no call returns both an entry-carrying bundle and an entry-less one.
5. `k_live_game_events_max_bytes == k_reliable_chunk_bytes`, and `k_game_events_per_datagram` is computed from `k_reliable_single_payload_overhead_bytes`.
6. `GameHost::restateLostState`'s room condition adds `chunkCount` of every owed summary; the `game_host.hpp` "Reliable outbox" bullet says so.
7. The stress harness prints `bundles=`, `entries=`, `seqs=`, `entries/seq=` and `bundles/seq=` on its reliable line and no `envelopes`.
8. Every production `ReliableStream` is constructed with epoch 0 in this part (part b changes that).

## Test contract

- `encodeReliableBundle` / `decodeReliableBundle`: round trip for 0 entries; 1 entry with seq 1, with seq UINT64_MAX; several entries with deltas 1 and large; `more` on any entry; empty entry bytes; ack 0 and UINT64_MAX; epoch 0 and UINT32_MAX. Size bound of the Doxygen for one entry of 8191 bytes with seq and ack at UINT64_MAX (at most 29 + 8191) and for 1-entry bundles of `k_reliable_chunk_bytes` bytes (at most `k_max_whole_payload_bytes`). Rejections, one case each: wrong type, 4 bytes, truncated ack or count varint, an 11-byte varint, first seq 0, delta 0, a delta that overflows past UINT64_MAX, an entry length one byte past the end, one trailing byte. `decodeReliableBundleEpoch`: equals the decoded epoch; throws on 4 bytes and on another type.
- `ReliableStream::send` and `chunkCount`, with chunk c = `max_bundle_bytes - k_reliable_single_payload_overhead_bytes` (use a small `max_bundle_bytes` in tests): sizes 0, 1, c, c + 1, 2c, 2c + 1 take 1, 1, 1, 2, 2, 3 seqs; `max_payload_bytes` accepted, `max_payload_bytes + 1` refused; with `outboxRoom()` equal to the count accepted, one less refused whole (nothing queued, `refusedSends` + 1).
- Reassembly: a chunked payload is delivered once, byte-identical, only when its last chunk arrives; chunks arriving reversed, one chunk duplicated, one chunk lost and resent; two chunked payloads back to back; a payload interleaved with no other payload (seqs are contiguous). A peer bundle whose pending payload would exceed `max_payload_bytes` delivers nothing for it and the next payload is delivered.
- Packing: with k due copies whose bundles must split, every bundle is at most `max_bundle_bytes`, every due copy appears in exactly one bundle, entries ascend across the returned bundles, and the number of bundles equals the greedy count (a copy that would overflow opens the next bundle). Copies per seq follow today's rules 1-4: port the existing rule tests (early offsets, fast retransmit, timeout, backoff, ride-along, caps, Karn samples) by counting entries instead of datagrams; their expected counts do not change.
- Ack: a drain with copies and an owed ack returns no entry-less bundle and every bundle's ack equals `deliveredSeq()`; with only an owed ack exactly one entry-less bundle; with neither, empty. Receiving an entry-less bundle makes no ack due (two streams exchanging only acks go quiet after one round). An entry-carrying bundle whose entries are all duplicates makes an ack due.
- Epoch: a bundle of another epoch delivers nothing, makes no ack due, retires nothing, does not count as an ack arrival (a fast retransmit that needs one does not fire), and raises `foreignBundles()` by one; `reset(e)` makes `epoch()` e and drained bundles carry e; `foreignBundles` and `refusedSends` survive `reset`.
- `GameHost` restate: a joiner owed a summary of n > `k_reliable_restate_room` chunks gets no restate (no hiccup line, `reliableRestates()` unchanged) while `outboxRoom()` is below `k_reliable_restate_room + n`, and exactly one restate with the summary and one hiccup line once it is not.
- Smoke (`src/unbound/net/` or `src/unbound/server/`, LoopbackLink with 5 % loss and 60 ms one way, `GameHost` plus one hand-driven joined stream with `joinedClientReliableConfig()`): the joiner receives every reliable payload the host queues over 10 s, each exactly once and in order, including a match summary larger than three chunks; on the same scene with 0 % loss every host seq goes out in exactly one copy and the host sends fewer bundles than seqs.
- Must not be tested: the literal values 17, 12, 29, 1163, 75 840 (relations above only); typical bundle byte counts; stress tally numbers.

## Playtest steps

None. Everything this part changes is asserted by the test contract or measured by the stress tally (sequencing step 4). Existing P-NET-29 (lossy Wi-Fi join with a map change) exercises the bundles as written; no step is superseded.

## Sequencing

1. New leaf: `src/unbound/net/reliable_bundle.{hpp,cpp}` and its `BUILD.bazel` target (deps `:messages`, `:fragment`, `//src/unbound/sync:varint`). Nothing uses it yet. Builds alone.
2. `ReliableStream` on bundles: `reliable_stream.{hpp,cpp}` (dep `:reliable_bundle`), `game_events.hpp` (dep `:reliable_bundle`, the two constants), `GameHost::restateLostState` and the `game_host.hpp` doc. Port the existing tests that call `onReliable`, `onReliableAck`, `encodeReliable`, `decodeReliable`, `encodeReliableAck`, `decodeReliableAck` or `k_reliable_envelope_header_bytes` to bundles (list them under "Tests I rewrote or deleted"). The old codecs in `messages.hpp` stay unused for this step; `unwrap` passes a type-22 datagram through unchanged.
3. Shared header, deletion only, one commit: remove the envelope codecs and `k_reliable_ack` from `messages.{hpp,cpp}`, add 22 to `k_unassigned_message_types`, reword the `k_reliable` comment ("both ways: a bundle of reliable payload copies with the sender's cumulative ack, net/reliable_bundle.hpp"), drop the `k_reliable_ack` cases in `game_host.cpp:1811-1813` and `tests/stress/stress_harness.cpp:93-94`, and the envelope tests in `messages_test.cc`.
4. Stress tally: `TrafficTally` gains `reliable_entries` (entries in received `k_reliable` bundles, counted by `decodeReliableBundle` before the unwrap) and `reliable_seqs` (the rise of `deliveredSeq()` across the unwrap), merged by addition; `stress_harness.cpp` prints `Reliable host to clients: bundles=<k_reliable datagrams> entries=<n> seqs=<m> entries/seq=<n/m> bundles/seq=<k/m>`.

Cannot run in parallel with parts b-d, `wire-snapshot-b`, `actions-in-inputs-a` to `-c` or `wire-renumber` (shared files: `messages.*`, `reliable_stream.*`, `game_host.cpp`).

## Open questions

None. (The game version is settled: no playtest build until the wire series ends, one row cut by the orchestrator after `PLAN-wire-renumber.md`; see Derived data.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data listed.
- [x] Playtest steps: none, none superseded.
- [x] No playtest or issue IDs introduced; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (`net -> sync` exists); no include cycle.
- [x] Blast radius counts measured with `bazel query` at `3f0aabf`.
- [x] Simulation invariants untouched (no sim code).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
