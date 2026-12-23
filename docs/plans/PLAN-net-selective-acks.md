# PLAN-net-selective-acks: resend only what was lost

Status: ready
Branch: feature/netcode-review
Pair: high
Backlog source: none. Runway `PLAN-RUNWAY-netcode-review.md`, piece NR-4; finding F2 of `/ai/unbound/docs/reports/2026-12-22-netcode-review.md`.
Concept sources: none (transport; no design row is touched).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Coded after `PLAN-net-unordered-events.md` (NR-3) is merged into the branch. Both change the same files.

## Goal

A receiver today can only say "I have everything up to N". After one loss the sender cannot see that the later messages arrived, so it sends them again: up to 1.29 copies per message on a bad link. After this plan the ack also names which later messages arrived. The sender stops resending them, and sends a lost message again as soon as the ack shows the loss.

The wire changes: one more field in every `k_reliable` bundle.

## Scope

In:
- A 32-bit mask of received seqs after the cumulative ack, in both directions, in every bundle and in the bare ack.
- A masked seq is retired at once.
- A seq is resent when three later send ticks are acked, or when one is and the seq is older than the round trip allows. This replaces today's fast retransmit.
- The ack fields form one unit with its own encode and read functions, so NR-8 can put it into `k_inputs`.

Out, do not add:
- Acks inside `k_inputs` (NR-8). No public stream function that takes a foreign ack.
- Changes to the joined client's early copy schedule, to `max_resends_per_drain`, to the timeout or the backoff formula.
- Duplicate copies on lossy links.
- A raised snapshot version. A game version cut: that happens once, at the branch end.
- `net/messages.hpp`. Its comment on `k_reliable` ("with the sender's cumulative ack, net/reliable_bundle.hpp") stays true, and nearly the whole tree includes that header.

## Current state

Read at `28b78dca0`, before NR-3. NR-3 adds to the receive half a set of seqs that were delivered early, and an empty closing entry after a chunked payload. It leaves the timing of the send half alone. `feature/physics-exact` changes no file in `net`, `session` or `tests/stress`.

- `src/unbound/net/reliable_bundle.{hpp,cpp}`: `u8 type | u32 epoch LE | varint ack | varint count | entries`. `decodeReliableBundleEpoch` reads bytes 1 to 4.
- `src/unbound/net/reliable_stream.{hpp,cpp}`, send half:
  - `applyAck(ack)` pops every seq up to `ack` from `m_outbox`, resets the backoff if it popped any, and holds a round-trip sample by Karn's rule.
  - `drainOutgoing` gives each seq at most one copy: (1) first send, (2) early offsets, (3) fast retransmit, (4) timeout or ride-along, at most `max_resends_per_drain` of (4).
  - Rule 3 covers only the front seq, only once.
  - `outboxRoom()` is `max_outbox - m_outbox.size()`.
- Where the duplicates come from: behind a gap every later seq reaches its timeout before the gap closes, and goes out again by rule 4.
- `GameHost` uses `outboxRoom()` to shed event batches (`k_event_outbox_reserve`) and to pace the delayed stream (`k_delay_outbox_reserve`), and `oldestUnackedFirstSent()` to release a joiner that has acked nothing for 500 ticks.
- `joinedClientReliableConfig()` sends every client message at fixed ages (1, 2, 3, 5, 8, 12, 16, 19 to 23 ticks) until it is acked. Client actions ride `k_inputs`, not this stream, so the client's stream carries few messages.
- `tests/stress/link_conditioner.hpp`: jitter is an extra delay from 0 to `jitter_ms`, and the client loop runs every 10 ms.

Measured (report, BASE `d9eb06fec`, `/ai/unbound/probes/netcode-review-1/`; `entries/seq` is copies received per seq delivered, so 1.00 is ideal at any loss):

| Clients | Ping / jitter / loss | `entries/seq` | File |
|---|---|---|---|
| 12 | 60 / 5 / 1 % | 1.06 | `hol_1.txt` |
| 12 | 60 / 5 / 3 % | 1.17 | `hol_2.txt` |
| 12 | 120 / 10 / 1 % | 1.11 | `hol_3.txt` |
| 12 | 120 / 10 / 3 % | 1.29 | `hol_4.txt` |
| 32 | 60 / 5 / 0 % | 1.00 | `run_32_60_0.txt` |
| 32 | 60 / 5 / 1 % | 1.07 | `run_32_60_1.txt` |

## Design

### Decisions

1. **The mask starts at `ack + 2`.** Seq `ack + 1` is missing by definition, so a bit for it would be wasted. Bit i stands for seq `ack + 2 + i`; the mask covers `ack + 2` to `ack + 33`.
2. **32 bits are enough.** At 120 ms and one seq per tick, a lost front is noticed after about 15 ticks and its resend is acked after about 12 more. The seqs beyond bit 31 were sent 33 or more ticks after the front, so their timeout has not run out by then. Beyond the mask a seq simply waits for the ack, as today.
3. **The mask is a varint.** It costs 1 byte when nothing is missing, at most 5.
4. **A set bit is a promise.** The receiver sets it for a seq it holds in the reorder buffer or has delivered early, never for one it dropped (window or byte cap). It never drops such a seq later. So the sender may forget it at once.
5. **Mask bits retire only seqs that went out.** Bits for seqs never sent, unknown or already retired do nothing. The cumulative ack works as today, also over seqs not sent yet.
6. **Evidence of loss is counted in send ticks, not in seqs.** All entries of one tick travel in one or few bundles and arrive together, so they are one piece of evidence. Jitter up to 20 ms reorders by at most 2 ticks, so three later ticks are safe where a count of three entries would not be.
7. **Two ways to call a seq lost.** Three later ticks acked, or one later tick acked and the seq's last copy older than `srtt + max(k_reliable_rto_granularity_ticks, rttvar)`. The second is today's age threshold, so a quiet stream with few later messages finds a loss about as early as today. The difference: today any arriving ack counts as evidence, now a later seq must have arrived. When that one is lost too, the timeout resends.
8. **Any seq, any number of times.** Each copy starts the evidence over: only seqs first sent after the last copy count. So a lost resend is found too.
9. **Loss resends share `max_resends_per_drain`.** Today's fast retransmit is uncapped, but it is one seq. Now many can be due at once, after a burst loss or against a hostile peer, and the cap bounds both.
10. **Loss resends leave the backoff alone.** Acks are arriving, so the link is alive.
11. **`outboxRoom()` counts the span from the lowest unacked seq to the newest, not the number of unacked seqs.** The receiver takes only `receive_window` (1024) seqs past the gap. If masked seqs freed room, an honest sender could run past that window. The numbers `GameHost` compares against keep their meaning.
12. **Karn's rule is unchanged and judges one ack as one set.** Cumulative and masked seqs of one bundle are retired together. The set gives a sample only when every seq in it went out exactly once. More samples will be clean, because a seq is acked when it arrives and not when the gap closes.
13. **No version guard in the bundle.** Builds of different versions already refuse each other at the handshake, and the version is cut at the branch end.

### Wire format

`u8 type | u32 epoch LE | varint ack | varint received_mask | varint count`, then the entries as before.

The three fields after the type byte are the ack unit. `decodeReliableBundleEpoch` still reads bytes 1 to 4.

| Constant | Before | After |
|---|---|---|
| `k_reliable_ack_max_bytes` (new) | - | 4 + 10 + 5 = 19 |
| `k_reliable_bundle_header_max_bytes` | 17 | 1 + 19 + 2 = 22 |
| `k_reliable_single_payload_overhead_bytes` | 29 | 34 |
| `k_reliable_chunk_bytes` | 1163 | 1158 |
| `k_game_events_per_datagram` | 12 | 12 (1152 / 92, rounded down) |

All but the first follow from the existing formulas.

### Send half

- `Pending` gains `bool retired`. A masked seq is marked, its `bytes` are freed, and it stays in `m_outbox` until everything before it is retired too. Retired seqs at the front are popped. So `m_outbox.size()` is the span of decision 11, `outboxRoom()` keeps its formula, and `front()` is always the lowest unacked seq.
- A counter keeps `unackedCount()`, which no longer is the deque's size.
- Every loop over `m_outbox` skips retired seqs, the ride-along scan included.
- `applyAck` takes the whole ack unit. It retires the cumulative part and the masked part, then judges backoff and Karn once for the union. "Newest retired seq" is the highest seq of the union.
- Evidence: the stream keeps the three newest distinct first-send ticks among the seqs retired so far (never-sent ones have none). For a seq with last copy at tick L: at least three later ticks are acked exactly when the oldest of the three is above L; at least one when the newest is above L. `reset()` clears them.
- `m_ack_untimed`, `m_latest_ack_tick` and `Pending::fast_resent` go. The held Karn sample stays.

### Receive half

One private function gives the current ack unit: epoch, `deliveredSeq()`, and the mask built from the reorder buffer and the early-delivered seqs of NR-3. All places that write a bundle use it: `drainOutgoing` with entries, `drainOutgoing` without, `drainAck`. The packing size uses the real encoded size of the unit. Bits whose seq would pass `UINT64_MAX` are not set.

When an ack is due does not change: only after a bundle with entries. So two idle peers still trade no acks.

### Hostile or broken peer

| Input | Effect |
|---|---|
| Ack above every seq ever queued | Retires what is queued, as today. It hurts only that peer. |
| Mask bits for seqs never sent | Nothing. |
| Mask only for the newest seqs, never the front | At most 32 seqs retire, then the mask cannot reach further. Resends stay within the cap per drain. The front ages and the host releases the joiner after 500 ticks. |
| Ack that goes backwards | Its statements are still true, so it is applied. It can retire masked seqs, never bring one back. |
| Mask above 32 bits | The decoder throws; the bundle changes nothing. |
| Foreign epoch | Dropped whole, as today. |

### Files

`src/unbound/net/reliable_bundle.{hpp,cpp}`, `src/unbound/net/reliable_stream.{hpp,cpp}`. No BUILD change, no new edge, no thread, no config key.

### Public API sketch

`net/reliable_bundle.hpp`:

```cpp
/// \brief How many seqs past the cumulative ack's gap an ack names one by one.
inline constexpr int k_reliable_ack_mask_bits = 32;

/// \brief What one end of a reliable stream has received: the unit every bundle carries.
struct ReliableAck {
    /// \brief The stream epoch it speaks of.
    std::uint32_t epoch = 0;
    /// \brief Every seq up to this one has arrived.
    std::uint64_t ack = 0;
    /// \brief Bit i set: seq ack + 2 + i has arrived too. Seq ack + 1 has not.
    std::uint32_t received_mask = 0;
    bool operator==(ReliableAck const&) const = default;
};

/// \brief The most bytes appendReliableAck writes: u32 epoch, a 10-byte and a 5-byte varint.
inline constexpr std::size_t k_reliable_ack_max_bytes = 4 + k_max_varint_bytes + 5;

/// \brief Appends `u32 epoch LE | varint ack | varint received_mask` to `out`.
void appendReliableAck(std::vector<std::byte>& out, ReliableAck const& ack);

/// \brief Reads what appendReliableAck wrote, starting at `pos`, and moves `pos` behind it.
/// \throws std::runtime_error ("net message: ...") when bytes are missing, on a malformed varint,
///   or on a mask above 32 bits. `pos` is then unspecified.
[[nodiscard]] ReliableAck readReliableAck(std::span<std::byte const> bytes, std::size_t& pos);

/// \brief One k_reliable datagram: the sender's ack unit and the payload copies it carries
///   (possibly none: a bare ack).
struct ReliableBundle {
    std::uint32_t epoch = 0;
    std::uint64_t ack = 0;
    std::vector<ReliableEntry> entries;
    /// \brief See ReliableAck::received_mask. On the wire it comes before the entries.
    std::uint32_t received_mask = 0;
    bool operator==(ReliableBundle const&) const = default;
};
```

The fields of `ReliableBundle` stay flat and the new one is last, so every existing initialiser keeps compiling. `greedyBundleCount` in `reliable_stream_test.cc` uses a positional one, `ReliableBundle{b.epoch, b.ack, {e}}`; a new field before `entries` would break it. `encodeReliableBundle` documents the new layout; its size bound uses the new header maximum. `decodeReliableBundle` also throws where `readReliableAck` does.

`net/reliable_stream.hpp`, changed contracts:

```cpp
    // onBundle, the ack part:
    /// \detail First its ack unit is applied, cumulative ack and mask together, as one set.
    ///   - It retires every unacked seq up to `ack`, and every seq the mask names that went out at
    ///     least once. Mask bits for any other seq do nothing, and a bit whose seq would pass
    ///     UINT64_MAX names none. A retired seq is never sent again.
    ///   - An ack unit older than one already applied is applied too: what it says stays true.
    ///   - One that retires at least one seq resets the backoff shift to 0 at once.
    ///   - Karn's rule: when every seq it retires went out exactly once, the first-send tick of the
    ///     highest one is held (further as before; "newest" means the highest seq it retires).
    ///   - The distinct first-send ticks of the seqs retired so far are the evidence drainOutgoing's
    ///     rule 3 uses.
    ///   (The bundle's entries: unchanged.)

    // drainOutgoing, rule 3 (replaces the fast retransmit):
    /// \detail 3. no early_resend_offsets left, and it counts as lost. With L its last send tick and
    ///      n the number of distinct ticks above L at which a seq retired by now was first sent, it
    ///      is lost when n >= k_reliable_loss_evidence_ticks, or when n >= 1, rttEstimate() has a
    ///      value and `now_ticks - L > srtt + max(k_reliable_rto_granularity_ticks, rttvar)`. One
    ///      copy, while fewer than max_resends_per_drain copies by rules 3 and 4 went out in this
    ///      call. The copy moves L, so the evidence starts over; a seq can be lost and resent any
    ///      number of times. Leaves the backoff shift alone. Checked before rule 4: when both apply
    ///      the copy counts as rule 3.
    ///   Rules 3 and 4 share max_resends_per_drain, taken in seq order. A lost or due seq past the
    ///   cap stays so for the next call.
    ///   Every bundle carries the ack unit: epoch(), deliveredSeq(), and in the mask bit i for every
    ///   seq deliveredSeq() + 2 + i, i below k_reliable_ack_mask_bits, that is buffered or was
    ///   delivered early. A seq onBundle dropped (window, byte cap) is not in it.

    /// \brief How many more seqs send would accept now: max_outbox minus the span from the lowest
    ///   unacked seq to the newest queued one, both included (0 when nothing is unacked).
    /// \detail Seqs the peer named in a mask still count while an earlier one is unacked. So the
    ///   newest seq is never max_outbox or more past the peer's lowest missing one.
    [[nodiscard]] std::size_t outboxRoom() const;

    /// \brief Unacked seqs in the outbox: queued and neither covered by an ack nor named by a mask.
    [[nodiscard]] std::size_t unackedCount() const;
```

New constant beside `k_reliable_rto_granularity_ticks`:

```cpp
/// \brief After how many later send ticks have been acked a seq counts as lost (RFC 5681's three
///   duplicate acks, counted in ticks because the entries of one tick travel together).
inline constexpr int k_reliable_loss_evidence_ticks = 3;
```

`oldestUnackedFirstSent()` keeps its contract: the lowest unacked seq. `drainAck` returns the ack unit in a bundle without entries. The Doxygen of `max_outbox` becomes "hard cap on the span from the lowest unacked seq to the newest queued one". `max_resends_per_drain` and `early_resend_offsets` name rule 3 in place of "fast retransmit". The paragraph after the rules ("a seq that went out once gets another copy only ...") is rewritten: on a peer whose acks name every seq before its age reaches the timeout or the rule-3 threshold, and that receives in order, every seq goes out exactly once.

### Blast radius

`bazel query` was not allowed while this plan was written. The coder runs `bazel query 'rdeps(//..., <target>)' | wc -l` for both targets first and puts the numbers into the message of the first commit. Counts by `grep` at `28b78dca0`:

| Header | Files that include it | Remark |
|---|---|---|
| `net/reliable_bundle.hpp` | 19 | `net/game_events.hpp` includes it, and 54 files include that one. A large rebuild. |
| `net/reliable_stream.hpp` | 49 | mostly server, net and session tests |

`reliable_bundle.hpp` changes in step 1 only. Size: 4 files in `src`, one module, about 80 turns.

### Derived data

None. Snapshot version, kernel hash, replay format (recordings hold unwrapped messages), hold tables and maps are untouched.

## Acceptance criteria

1. A bundle that shows seq 1 missing and seqs 2 to 5 received makes the sender keep only seq 1; seqs 2 to 5 never go out again.
2. A seq behind which three later send ticks are acked goes out at the next `drainOutgoing`, before its timeout.
3. No call returns more than `max_resends_per_drain` copies by rules 3 and 4 together.
4. A sender that gets only masks, never the cumulative ack, refuses a send once its newest seq would be `max_outbox` past its lowest unacked one.
5. Every bundle, bare ones included, is at most `max_bundle_bytes`.
6. Stress harness with the commands of "Sequencing" step 4. Each line also prints `refused=0 events_shed=0`. The table of measured values stands in the message of the last commit.

| Clients | Ping / jitter / loss | Before | Must be at most |
|---|---|---|---|
| 12 | 60 / 5 / 0 % | not measured | 1.01 |
| 12 | 60 / 5 / 1 % | 1.06 | 1.03 |
| 12 | 60 / 5 / 3 % | 1.17 | 1.06 |
| 12 | 120 / 10 / 1 % | 1.11 | 1.04 |
| 12 | 120 / 10 / 3 % | 1.29 | 1.08 |

   The bounds are derived, not measured. What remains is a copy whose ack was lost with no later bundle in time (at most about the loss rate) and a rare early loss call (jitter), plus 1 to 2 % for the spread between runs. Step 4 says what to do when one is missed.
7. `net/messages.hpp`, `net/game_events.hpp` and `server/game_host.cpp` are not in the diff.

## Test contract

Codec:
- Round trip of `ReliableAck` for mask 0, 1, the top bit, all bits; ack 0 and `UINT64_MAX`; epoch 0 and maximum. Read at a `pos` above 0; `pos` ends behind the unit.
- Size: never above `k_reliable_ack_max_bytes`. One byte for a zero mask.
- Throws: every truncation of a valid unit, a malformed varint, a mask of 2^32.
- `ReliableBundle` round trip with a mask, with and without entries; the documented byte layout; the size bounds; `decodeReliableBundleEpoch` still reads the epoch; bytes after the last entry still throw.

Receiver:
- No gap: mask 0. Seq 1 missing, 2 and 4 here: ack 0, bits 0 and 2.
- The edges: seq `ack + 33` sets the top bit, `ack + 34` sets none.
- An early-delivered seq (stream with an `unordered` predicate) sets its bit like a buffered one.
- An entry dropped by the byte cap or the window sets none.
- `drainAck`, the bare bundle and every bundle with entries carry the same unit. When the gap fills, ack rises and the mask moves with it.
- An ack is due only after a bundle with entries.

Sender:
- Masked seqs retire at once: `unackedCount` falls, `outboxRoom` does not while an earlier seq is missing, and rises by the whole span when that one is acked.
- Bits for a queued but never drained seq, for a seq never queued, and for a retired one change nothing.
- An older ack unit after a newer one: retires what it names, brings nothing back.
- Loss by evidence: acked seqs from two later ticks, no resend; from three, resend at the next drain. Three seqs of the same later tick count once.
- Loss by age: one later tick acked; no copy while the last copy's age is at the threshold, one copy one tick past it. Without an estimate this path does not fire.
- After a resend, the same evidence does not fire again; three newer ticks do.
- Not only the front: with two seqs lost, both are resent.
- The cap: more lost seqs than `max_resends_per_drain`: the oldest go first, the rest in the next call. First sends and early copies are never held back by it.
- A seq with early offsets left gets no loss resend. A masked seq gets no further early copy and no ride-along copy.
- Backoff: raised by a front timeout, reset by an ack that retires only masked seqs.
- Karn: a unit that retires only seqs sent once gives a sample, timed from the highest one; one with any resent seq gives none; cumulative and masked part count as one set. `resent_sample_after_acks` counts one per unit.
- `oldestUnackedFirstSent` is the lowest unacked seq's also after higher ones were masked.
- `reset` clears evidence and masks: the first seqs of the new epoch are not taken as lost.
- Reordering by two ticks alone causes no resend.

Both directions: two streams with traffic each way, seeded 30 % loss and reordering: every payload once, ordered ones in order, both outboxes empty at the end, and both ends silent after that.

Smoke scenario: host and client configs (`GameHost` with a joined client stream over a `LoopbackLink`, 60 ms one way, 3 % loss, as in `reliable_transport_smoke_test.cc`): everything arrives. Counted over the seqs first seen more than one way after the host's first round-trip sample (`estimate_tick` in that test), the client receives fewer than 1.10 copies per seq. Earlier seqs do not count: the host's first timeout (5 ticks) is below this link's round trip (12 ticks), so they go out twice without any loss.

Existing tests to rewrite:
- `ReliableStreamFastRetransmitTest.*`, `ReliableStreamEpochTest.AForeignBundleIsNoAckArrivalForTheFastRetransmit`, `ReliableStreamBundleAckTest.AnEntryCarryingBundleCountsAsAnAckArrivalForTheFastRetransmit`: they pin the old rule 3, which fired on any arriving ack. The new one needs an acked later seq.
- `reliable_bundle_test.cc`, "The documented wire layout".
- Test clients that fake a stalled peer by setting `bundle.ack = 0` (`pump` in `game_host_resync_test.cc`, `step` in `game_host_delay_stream_test.cc`) must set `received_mask = 0` too. Otherwise the mask would name the wrong seqs.

Not to be tested: the bounds of criterion 6 in a unit test, the internal containers, the value of the evidence constant beyond "that many ticks".

## Playtest steps

None. The harness measures the result, and P-NET-60 of `PLAN-net-unordered-events.md` covers how a lossy link feels.

## Sequencing

Each step builds.

0. Before any edit, when the orchestrator says the machine is free: run the commands of step 4 on the untouched branch and check the sanity line there. Keep the five lines for the last commit's message.
1. `reliable_bundle`: `ReliableAck`, `appendReliableAck`, `readReliableAck`, the new field, constants and Doxygen. The stream writes mask 0 and ignores what it reads. Works as before.
2. `reliable_stream`, receive half: the ack unit with its mask, used in every place that writes a bundle; the packing size.
3. `reliable_stream`, send half: `retired`, the counter, `applyAck` on the unit, evidence, the new rule 3, the shared cap; remove the old fast-retransmit state. Rewrite the class Doxygen.
4. Measure, when the orchestrator says the machine is free (4 jobs at most, `.bazelrc.local`). This is the second run; step 0 was the first:
   ```sh
   bazel build //tests/stress:stress_harness //maps:ubd_drop
   run() { bazel-bin/tests/stress/stress_harness --map "$PWD/bazel-bin/maps/ubd_drop.map.ubd" --clients 12 --duration 25 --port 7941 --ping "$1" --jitter "$2" --loss "$3" | grep "^Reliable host"; }
   run 60 5 0; run 60 5 1; run 60 5 3; run 120 10 1; run 120 10 3
   ```
   About 3 minutes per set.
   - Sanity line (step 0): the run gives the report's 1.06, 1.17, 1.11 and 1.29, each within 0.05 (the last within 0.09). If not, the setup differs from the report's: stop and tell the orchestrator before comparing anything.
   - Bounds of criterion 6 met: done.
   - One missed by at most 0.02: run that line three times and take the median.
   - Still missed, or missed by more: count the copies by rule (3 by evidence, 3 by age, 4) in a throwaway build. Mostly 3 by age: jitter fools the threshold; report the count, do not tune. Mostly 4: a masked or acked seq still times out, or bare acks are missing; that is a bug, fix it. Do not change a constant or a bound without the planner.

Not in parallel with NR-3, nor with anything else in `net/reliable_*`.

Follow-ups, not in this plan: the ack unit in `k_inputs` (NR-8), which calls `appendReliableAck` and `readReliableAck` and then needs a public way to hand a unit to the stream.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan (no library behaviour is relied on).
- [x] Geometric, manoeuvre or search premises: none. Baselines come from `probes/netcode-review-1/`, BASE `d9eb06fec`. The bounds of criterion 6 are derived; no probe ran for this plan, and step 4 measures them.
- [x] Playtest steps: none needed; the reason is given.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in from `grep`; the `rdeps` counts are the coder's first command; the shared header is a step of its own; the plan fits the size limit.
- [x] Simulation invariants hold: no kernel code is touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
