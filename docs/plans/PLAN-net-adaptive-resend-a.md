# PLAN-net-adaptive-resend-a: a reliable stream that times its resends from the measured round trip

Status: done
Pair: high
Backlog source: docs/reports/2026-12-10-netcode-16v16-audit.md (findings #1, #3, #4, plan A step 1) plus the netcode feels-local work. The developer's standing rule for this work: "local feel must be ping independent: shots fired fire exactly when and where I press them; late external forces are fine and may be blended toward the truth. Anything fixable losslessly is auto-go. Resends must adapt to the RTT (more latency only for lost packets, no flooding)."
Concept sources: guidance/unbound - netcode.csv row `(user),local filter gets updated continuously with local input and as often as possible by server data`. No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This is part a of three. Part a (this file) changes `ReliableStream` and migrates every construction site with configs that keep today's timing on the client side. Part b (`PLAN-net-adaptive-resend-b.md`) gives the host its RTT samples, the ack-only flush after `poll()` and the RTT telemetry. Part c (`PLAN-net-adaptive-resend-c.md`) gives the joined client and the stress client their early-resend schedule, ping-fed RTT and the drain suppression during a pending reliable restart. b and c both need a merged first.

## Goal

Every reliable payload today is resent on a fixed timer (host: every 5 ticks; client: every tick) whatever the round trip. That multiplies traffic by about RTT / 50 ms on the host (2.1 envelopes per message measured at 60 ms) and RTT / 10 ms + 2 on the client, and floods a peer that stopped answering. After this part, `ReliableStream` keeps an RFC 6298 round-trip estimate in the caller's ticks, resends only when the measured timeout expires, backs off against a silent peer, fast-retransmits a lost front payload once, and can follow a fixed early-resend schedule that parts b and c use to keep the client's lost-action recovery exactly as fast as today inside the late window. Nothing changes on the wire.

## Scope

- In:
  - `ReliableStreamConfig`: `resend_interval_ticks` removed; `initial_rto_ticks`, `min_rto_ticks`, `max_rto_ticks`, `early_resend_offsets` added; `max_resends_per_drain` default 16, now applying to timeout resends only.
  - RFC 6298 estimator per stream in caller ticks (`addRttSample`, `rttEstimate`, `rtoTicks`), Karn's rule for ack-derived samples.
  - Exponential backoff of the timeout (shift up to 3, capped at `max_rto_ticks`, reset by any ack that retires a payload).
  - RACK-style fast retransmit of the front payload, at most once per payload.
  - Early-resend schedule: a copy at each configured age after the first send, uncapped.
  - `drainAck(now_ticks)`: the owed ack alone, without payloads (used by part b).
  - Migration of every `ReliableStreamConfig` construction (production and tests) listed below.
- Out (non-goals and follow-ups):
  - Host RTT samples from `k_snapshot_ack`, the ack-only flush after `poll()`, `GameHost::joinerRtts`, the `[serve]` RTT line, the stress ratio line: part b.
  - The client's early schedule, its ping-fed samples, the stress client's config and monotonic stream clock, the drain suppression while a reliable restart is pending: part c.
  - Any wire change: one bundle datagram with a piggybacked ack, selective acks, a stream epoch or Hello nonce (audit #27, #23 (b)), actions carried in `k_inputs` (#3b), unordered lanes (#28). None of these is in this plan.
  - Back-dating impulses of late actions (issue 26-10-19-13).

## Current state

- `src/unbound/net/reliable_stream.hpp:35-53` `ReliableStreamConfig`: `resend_interval_ticks = 20` (:39), `max_outbox = 1024`, `receive_window`, `max_reorder_bytes`, `max_resends_per_drain = 64` (:52).
- `reliable_stream.hpp:130-137` private `Pending`: `seq`, `payload`, `last_sent_tick`, `first_sent_tick`. No send count, no estimate, no backoff.
- `src/unbound/net/reliable_stream.cpp:49-52` `onReliableAck` pops every covered payload; a non-advancing ack is ignored. `:54-69` `unwrap` routes `k_reliable` to `onReliable` and `k_reliable_ack` to `onReliableAck`.
- `reliable_stream.cpp:71-92` `drainOutgoing`: first sends uncapped; a payload is due when `now - last_sent >= resend_interval_ticks` (:81); at most `max_resends_per_drain` resends per call, oldest first (:82); then the owed ack. `onReliable` (:22-46) makes an ack due on every envelope, duplicates included (:25).
- `reliable_stream.cpp:101-108` `reset` clears both halves except `m_refused_sends`.
- Production configs:
  - Host: `src/unbound/server/game_host.cpp:1307-1308` `ReliableStreamConfig{.resend_interval_ticks = m_snapshot_period_ticks}` (5 ticks), drained once per tick at the end of `GameHost::tick` (`:2213-2219`) with `m_ticks_since_start`, which `tick()` increments at `:1958` before the drain. `poll()` (`:1683-1711`) runs before `tick()` and reads the value the last drain used.
  - Client: `src/unbound/session/client_session.cpp:476` `ReliableStreamConfig{.resend_interval_ticks = 1}`, drained twice per loop (`:993` after receive, `:1212` after predict) with `reliable_now_ticks` (incremented at `:600`).
  - Stress client: `tests/stress/stress_client.hpp:157` `ReliableStreamConfig{.resend_interval_ticks = 1}`.
- Test constructions that name the removed field or rely on field order (positional aggregate initialisation would silently change meaning once the field list changes):
  - `src/unbound/net/reliable_stream_test.cc:157, :185, :212` `{5, 1024}`; `:230` `{20, 2}`; `:329` `{.resend_interval_ticks = 1}`; `:397` `{.resend_interval_ticks = 1, .max_resends_per_drain = 3}`.
  - `src/unbound/net/net_session_test.cc:1094` `{.resend_interval_ticks = k_snapshot_cadence}`.
  - `src/unbound/net/client_actions_smoke_test.cc:251, :376, :544` `{1, 1024}`.
  - `src/unbound/net/controls_batch_smoke_test.cc:110` `{1, 1024}`.
  - `src/unbound/net/moving_fire_smoke_test.cc:156` `{1, 1024}`.
  - Every other construction uses `ReliableStream{}` / `ReliableStreamConfig{}` or designated fields that stay (`.max_outbox`, `.receive_window`, `.max_reorder_bytes`), e.g. `game_host_resync_test.cc:407`, `snapshot_delta_test.cc:820`.
- STATUS: `docs/status/network.md` line 8 (the reliable stream paragraph) describes the per-drain cap; the orchestrator rewrites it when the plan lands.
- Issues: none closed. Issue 26-11-04-15 (b) (stale Welcome during an outage) stays open; part c narrows it.

## Design

Module: `net` only (`src/unbound/net/reliable_stream.{hpp,cpp}`), plus one-line config migrations in `server`, `session` and `tests/stress`, and test-file migrations in `net`. No new target, no new dependency edge.

### Clocks and sample timing

The stream still reads no clock. It has two kinds of calls:
- Clock-free ingest: `send`, `onReliable`, `onReliableAck`, `unwrap`, `addRttSample`.
- Clocked calls: `drainOutgoing(now_ticks)` and the new `drainAck(now_ticks)`.

An ack datagram ingested by `onReliableAck` (or `unwrap`) is timed by the next clocked call: that call's `now_ticks` becomes the ack's arrival tick. This gives the right sample on every caller without a clock parameter on `unwrap` (which has about 25 test call sites):
- Host: `poll()` ingests with `m_ticks_since_start == T`; the next clocked call is the end-of-tick drain at `T + 1` (or, after part b, `drainAck(T + 1)` right after `poll()`). A payload first sent at the drain of tick T and acked in the very next poll therefore samples 1 tick, not 0: the one-tick low bias the analysis found is gone by construction.
- Client: the receive at the top of loop L ingests; the `:993` drain of the same loop passes `L`.

### Estimator (RFC 6298 in ticks)

State: `std::optional<RttEstimate>`, doubles (telemetry, not sim state; GUIDELINES' fixed-point rule covers authoritative state only).
- Every sample R (from `addRttSample` or from an ack) is first clamped to `[0, max_rto_ticks]`, so an ack that arrives after a map-load stall cannot poison the estimate.
- First sample: `srtt = R`, `rttvar = R / 2`.
- Later samples: `rttvar = 0.75 * rttvar + 0.25 * |srtt - R|`, then `srtt = 0.875 * srtt + 0.125 * R` (rttvar uses the old srtt).
- `rtoTicks()`: `initial_rto_ticks` with no sample; otherwise `clamp(ceil(srtt + max(k_reliable_rto_granularity_ticks, 4 * rttvar)), min_rto_ticks, max_rto_ticks)`.
- `k_reliable_rto_granularity_ticks = 2`: one tick for the receiver's drain quantization, one for the sender's poll quantization (engineering choice from the analysis). With it, a steady link's timeout settles at `srtt + 2` ticks.

### Karn's rule

`Pending` gains `std::uint32_t sends` (every datagram carrying the payload counts: first send, early copy, fast retransmit, timeout resend). When an ack retires payloads, it yields a candidate sample only if every payload it retires has `sends == 1` (a retired payload that was never drained counts as not clean). The candidate is the first-send tick of the newest payload it retires. The next clocked call turns the held candidate into the sample `now_ticks - first_sent` and feeds it to the estimator; at most one ack-derived sample per clocked call, from the newest clean candidate since the previous clocked call. An ack that yields no candidate (it retires nothing, or a payload that was resent or never drained) leaves an already-held candidate in place.

### Backoff

One `int` shift per stream, 0 to `k_reliable_max_backoff_shift = 3`. A timeout resend is due when `now - last_sent >= min(rtoTicks() << shift, max_rto_ticks)`. A clocked call whose timeout resends include the front payload (the lowest unacked seq) raises the shift by one, up to 3, after the call (every payload in that call is judged with the shift the call started with). Any ack that retires at least one payload resets it to 0. Against a peer that never acks, the front is resent at intervals rto, 2 rto, 4 rto, 8 rto, 8 rto, ... (each capped at `max_rto_ticks`).

### Early-resend schedule

`early_resend_offsets` (strictly increasing ages, each at least 1): `Pending` gains `std::size_t next_offset`. In a clocked call, while `next_offset < offsets.size()` and `now - first_sent >= offsets[next_offset]`, the payload sends one copy and `next_offset` advances past every offset `<= now - first_sent` (a late call sends one copy, not several). While offsets remain, the payload is not eligible for fast retransmit or timeout resends. After the last offset its timeout timer runs from that copy's `last_sent`. Early copies never count against `max_resends_per_drain`. Part c sets the client's offsets; the host uses none.

### Fast retransmit (RACK-style)

In a clocked call the front payload F gets one fast retransmit when all hold:
- F went out exactly once (`sends == 1`) and was never fast-retransmitted (`Pending::fast_resent`);
- an estimate exists;
- the payload right after F in the outbox has gone out, with first-send tick t, and the stream's latest ack arrival tick is greater than t (some ack was timed after a later payload left, so the peer is answering);
- `now - F.first_sent > srtt + max(k_reliable_rto_granularity_ticks, rttvar)`.

It is uncapped, does not touch the backoff shift, sets `last_sent = now`, and counts as a send (so Karn's rule drops its ack's sample). With rttvar at or below half a tick the two thresholds give the same tick or the timeout's is one tick earlier: the timeout is due at age `>= ceil(srtt + 2)`, this rule at age `> srtt + 2`. When both are reached in the same call, rule 3 below is checked first, so that copy is the fast retransmit (no shift raise). Under jitter this rule fires up to `3 * rttvar` earlier than the timeout, which is the only case where it gains anything. On the client, F's offset-1 copy always goes out first (`sends` becomes 2), so this rule never fires there.

### drainOutgoing order

At the start of the call: time any acks ingested since the previous clocked call (latest ack arrival tick = `now_ticks`), feed the held Karn candidate. Then for each unacked payload in seq order, at most one datagram:
1. never sent: first send (`first_sent = last_sent = now`, `sends = 1`), uncapped;
2. else, early copy if the next offset's age is reached, uncapped;
3. else, if it is the front: fast retransmit if eligible, uncapped;
4. else, timeout resend if due and fewer than `max_resends_per_drain` timeout resends went out in this call; a due payload past the cap stays due.

Then the owed ack, if any (uncapped). `drainAck(now_ticks)` does the same timing step, then returns only the owed ack (clearing the debt) or nullopt; it sends no payload.

### reset

Also clears the estimate, the shift, the held candidate and the latest ack arrival tick. `refusedSends` still survives.

### Numbers

| Constant / default | Value | Source |
|---|---|---|
| `k_reliable_rto_granularity_ticks` | 2 | analysis #1 (a): drain + poll quantization |
| `k_reliable_max_backoff_shift` | 3 | developer decision |
| `initial_rto_ticks` default | 20 | today's `resend_interval_ticks` default |
| `min_rto_ticks` default | 3 | the host floor (the analysis showed 2 is spurious on a LAN) |
| `max_rto_ticks` default | 100 | 1 s, far below the 500-tick stuck release (`game_host.cpp:1930-1937`) |
| `max_resends_per_drain` default | 16 | developer decision (#4): at most 1,600 timeout resends/s per stream |
| Host joiner stream | initial 5, min 3, max 100, no offsets, cap default | developer decision (5 = today's interval until the first sample) |

### Config migration (keeps today's timing where the plan does not change it)

Rule for a migrated site: `resend_interval_ticks = k` becomes `.initial_rto_ticks = k, .min_rto_ticks = k, .max_rto_ticks = k`; with the timeout pinned and the backoff capped at `max_rto_ticks = k`, every timeout resend follows today's k-tick cadence. One difference remains where `k > 2`: once an ack-derived sample exists, the front payload can get its single fast retransmit before age k (at age `> srtt + max(2, rttvar)`). This affects only the pinned-5 test streams (`reliable_stream_test.cc` loss tests, `net_session_test.cc`), whose assertions are behavioural (delivered exactly once, in order) and still hold. At `k = 1` the timeout always comes first, so the client, stress-client and smoke-test streams are byte-for-byte today's. Where the site relied on the old cap default 64, add `.max_resends_per_drain = 64`. Positional initialisers become designated.

The stress client still passes its per-spawn `m_tick` (which restarts at 0, `tests/stress/stress_client.cpp:463`) until part c gives it a monotonic clock. That breaks `drainOutgoing`'s `\pre` exactly as it bends today's interval rule: negative ages are not due, so with the 1-tick pinned config the behaviour is today's. Part a leaves it alone.

Existing tests that pump a real `GameHost` (`src/unbound/server/*_test.cc`, `src/unbound/session/*_test.cc`, the smoke tests in `src/unbound/net/`) now meet the host's adaptive config: timeout 5 ticks until the first sample, then `srtt + 2` or more, doubling up to 40 ticks (5 << 3) or more against a client that stops acking. If one of them fails only because a resend now comes later than its pump loop waits, lengthen the loop (for example "200 ticks" to "400 ticks"). Never weaken or delete a behavioural assertion. Name every such test in the hand-off.
- `game_host.cpp:1307-1308`: the final host config. A file-local helper in `game_host.cpp`'s anonymous namespace, `ReliableStreamConfig hostJoinerStreamConfig()`, returns `{.initial_rto_ticks = 5, .min_rto_ticks = 3, .max_rto_ticks = 100}` with named constants (`k_host_stream_initial_rto_ticks = 5`, `k_host_stream_min_rto_ticks = 3`, `k_host_stream_max_rto_ticks = 100`). The name keeps it apart from part c's client-side `joinedClientReliableConfig()`.
- `client_session.cpp:476` and `stress_client.hpp:157`: `{.initial_rto_ticks = 1, .min_rto_ticks = 1, .max_rto_ticks = 1, .max_resends_per_drain = 64}` (today's every-tick resend; part c replaces it). Rewrite the comment above `:476` (`:471-475`) to say the stream resends every iteration until acked; no history.
- `net_session_test.cc:1094`: `{.initial_rto_ticks = k_snapshot_cadence, .min_rto_ticks = k_snapshot_cadence, .max_rto_ticks = k_snapshot_cadence, .max_resends_per_drain = 64}`.
- `client_actions_smoke_test.cc:251, :376, :544`, `controls_batch_smoke_test.cc:110`, `moving_fire_smoke_test.cc:156`: `{.initial_rto_ticks = 1, .min_rto_ticks = 1, .max_rto_ticks = 1, .max_resends_per_drain = 64}`; adjust their "resend 1" comments to "resends every tick".
- `reliable_stream_test.cc`: `:157, :185, :212` pinned at 5 with cap 64; `:230` pinned at 20 with `.max_outbox = 2`; `:329` pinned at 1; `:397` pinned at 1 with `.max_resends_per_drain = 3`. These are compile migrations by the coder; assertions stay as they are. The comment at `:155-156` ("a resend cadence near the link's round trip") becomes "a timeout pinned near the link's round trip". Drop the `/*resend_interval_ticks=*/` comments with the positional form. The coder lists the migrations in the hand-off so the tester audits them.

### Lost-packet latency this accepts

On the host-to-client stream, recovery of a lost payload moves from 5 ticks after the send to the measured timeout (about RTT + 2 ticks on a steady link, less with fast retransmit under jitter). Two of those messages are feedback on the player's own shots: `k_hit_confirm` drives the hit marker (`client_session.cpp:866-868`, `session_view.setHit`; the hit sound is predicted locally) and `k_action_verdicts` corrects own-action prediction. Their loss now costs about one RTT instead of 50 ms. After a downlink outage long enough to back the timer off (three unanswered timeouts), the first resend after the link heals can come up to `max_rto_ticks` (1 s) after the previous one. Everything behind it on the ordered stream (events, hit confirms, chat) waits that long, and the first ack that retires a payload restores the short timeout. Snapshots, and so own movement and corrections, are unreliable traffic and do not wait. This is the "more latency only for lost packets" the developer accepted; the happy path is unchanged (first sends are immediate). The client's own actions keep today's recovery speed inside the late window through the schedule of part c.

### Public API sketch

```cpp
/// \brief Clock granularity, in ticks, added to the smoothed round trip in the retransmission
///   timeout and in the fast-retransmit threshold.
/// \detail One tick for the receiver's drain quantization, one for the sender's poll
///   quantization: a steady link's timeout settles at srtt + 2 ticks.
inline constexpr double k_reliable_rto_granularity_ticks = 2.0;

/// \brief The most doublings of the retransmission timeout while timeout resends of the front
///   payload go unanswered.
inline constexpr int k_reliable_max_backoff_shift = 3;

/// \brief A smoothed round-trip estimate in the caller's ticks (RFC 6298).
struct RttEstimate {
    /// \brief Smoothed round trip.
    double srtt_ticks = 0.0;
    /// \brief Smoothed mean deviation of the round trip.
    double rttvar_ticks = 0.0;
};

/// \brief Timing and size knobs for one endpoint's reliable sub-stream.
/// \detail Time is counted in whole ticks supplied by the caller; this layer never reads a clock.
/// \pre `1 <= min_rto_ticks <= initial_rto_ticks <= max_rto_ticks`; `early_resend_offsets` is
///   strictly increasing and every entry is at least 1; `max_resends_per_drain >= 1`. A violated
///   precondition is a programming error: delivery stays in order and nothing throws, but the
///   resend timing is unspecified.
struct ReliableStreamConfig {
    /// \brief Retransmission timeout, in ticks, until the first round-trip sample.
    std::int64_t initial_rto_ticks = 20;
    /// \brief Floor of the computed timeout.
    std::int64_t min_rto_ticks = 3;
    /// \brief Ceiling of the computed timeout, of the backed-off timeout and of every round-trip
    ///   sample.
    std::int64_t max_rto_ticks = 100;
    /// \brief Ages after its first send, in ticks, at which an unacked payload goes out again
    ///   whatever the timeout. Empty: none.
    /// \detail While a payload has offsets left it gets neither a fast retransmit nor a timeout
    ///   resend; after its last offset its timeout runs from that copy. Never capped.
    std::vector<std::int64_t> early_resend_offsets;
    /// \brief Hard cap on unacked payloads.
    /// \detail Past it a new payload is refused (send returns false and refusedSends counts it):
    ///   a peer this far behind is gone, not merely lagging, and the outbox must stay bounded.
    std::size_t max_outbox = 1024;
    /// \brief See k_reliable_receive_window; must be at least the peer's max_outbox.
    std::uint64_t receive_window = k_reliable_receive_window;
    /// \brief See k_reliable_max_reorder_bytes.
    std::size_t max_reorder_bytes = k_reliable_max_reorder_bytes;
    /// \brief The most timeout resends one clocked call sends.
    /// \detail Timeout resends go oldest first; a due payload past the cap stays due for the next
    ///   call. First sends, early-schedule copies, the fast retransmit and the ack never count
    ///   against it, so neither a new payload nor a scheduled copy is ever held back.
    std::size_t max_resends_per_drain = 16;
};

class ReliableStream {
   public:
    /// \brief Ingest one k_reliable_ack datagram, retiring everything it covers.
    /// \detail Clock-free; its effects that need a time are applied at the next clocked call
    ///   (drainOutgoing or drainAck), whose `now_ticks` becomes this ack's arrival tick:
    ///   - Karn's rule: when every payload it retires went out exactly once (one datagram: no
    ///     early copy, fast retransmit or timeout resend), the first-send tick of the newest one it
    ///     retires is held; the next clocked call feeds `now_ticks - that tick` to the estimator
    ///     exactly as addRttSample would. A later clean ack before that call replaces the held
    ///     tick. An ack that retires a payload never drained, or any resent one, holds nothing
    ///     of its own and leaves a tick already held by an earlier clean ack in place.
    ///   - An ack that retires at least one payload resets the backoff shift to 0 at once.
    ///   - Every ack datagram, retiring or not, counts as an ack arrival for the fast-retransmit
    ///     rule (see drainOutgoing).
    ///   An ack at or below the newest already retired seq retires nothing.
    void onReliableAck(std::vector<std::byte> const& datagram);

    /// \brief The datagrams to hand to Channel::send this tick.
    /// \pre `now_ticks` is at least the value of every earlier drainOutgoing or drainAck call on
    ///   this stream since construction or reset(). A smaller value is a programming error: no
    ///   throw, negative ages count as not due, samples clamp to 0.
    /// \detail First, every ack ingested since the previous clocked call takes `now_ticks` as its
    ///   arrival tick, and a held Karn sample is fed. Then each unacked payload, in seq order,
    ///   gets at most one datagram, by the first rule that applies:
    ///   1. never sent: its first send; `now_ticks` becomes its first-send tick (see
    ///      oldestUnackedFirstSent). Uncapped.
    ///   2. early_resend_offsets left and its age `now_ticks - first-send tick` has reached the
    ///      next one: one copy, and every offset not above the age is used up. Uncapped.
    ///   3. it is the front (lowest unacked seq), it went out exactly once, it was never fast
    ///      retransmitted, rttEstimate() has a value, the payload right after it went out at tick
    ///      t and some ack arrived at a tick above t, and its age exceeds
    ///      `srtt + max(k_reliable_rto_granularity_ticks, rttvar)`: one fast retransmit. At most
    ///      once per payload. Uncapped; leaves the backoff shift alone. Checked before rule 4, so
    ///      when both apply in one call the copy is the fast retransmit.
    ///   4. no offsets left and `now_ticks - last send >= min(rtoTicks() << shift,
    ///      max_rto_ticks)`: a timeout resend, while fewer than max_resends_per_drain timeout
    ///      resends went out in this call; a due payload past the cap stays due. A call whose
    ///      timeout resends include the front payload raises the shift by one, up to
    ///      k_reliable_max_backoff_shift, effective from the next call (every payload in this
    ///      call is judged with the shift the call started with).
    ///   Every datagram sets the payload's last-send tick to `now_ticks`. Last comes the
    ///   cumulative ack when one is owed (uncapped).
    ///   On a peer that acks every payload within rtoTicks() of its first send and an empty
    ///   early_resend_offsets, every payload goes out exactly once.
    [[nodiscard]] std::vector<std::vector<std::byte>> drainOutgoing(std::int64_t now_ticks);

    /// \brief The owed cumulative ack alone, or nullopt when none is owed.
    /// \pre As drainOutgoing's for `now_ticks`.
    /// \detail Times the acks ingested since the previous clocked call and feeds a held Karn
    ///   sample exactly as drainOutgoing does, then returns the ack and clears the debt. Sends no
    ///   payload, first sends included: the next drainOutgoing sends them.
    [[nodiscard]] std::optional<std::vector<std::byte>> drainAck(std::int64_t now_ticks);

    /// \brief Feed one round-trip sample measured outside the stream (a ping echo, a snapshot
    ///   ack), in the caller's ticks.
    /// \detail The sample is clamped to `[0, max_rto_ticks]`. With no estimate yet:
    ///   `srtt = R`, `rttvar = R / 2`. Otherwise `rttvar = 0.75 rttvar + 0.25 |srtt - R|`, then
    ///   `srtt = 0.875 srtt + 0.125 R`. Leaves the backoff shift alone. Clock-free.
    void addRttSample(std::int64_t sample_ticks);

    /// \brief The current estimate; nullopt before the first sample and after reset().
    [[nodiscard]] std::optional<RttEstimate> rttEstimate() const;

    /// \brief The retransmission timeout before backoff, in ticks.
    /// \detail initial_rto_ticks without an estimate; otherwise
    ///   `clamp(ceil(srtt + max(k_reliable_rto_granularity_ticks, 4 rttvar)), min_rto_ticks,
    ///   max_rto_ticks)`.
    [[nodiscard]] std::int64_t rtoTicks() const;

    /// \brief Drop both halves' state, so a (re)connecting peer never inherits a backlog, a
    ///   sequence number or a round-trip estimate from the previous session.
    /// \detail Also clears the estimate, the backoff shift, a held Karn sample and the ack
    ///   arrival record. refusedSends survives.
    void reset();

    // send, onReliable, unwrap, oldestUnackedFirstSent, outboxRoom, deliveredSeq, unackedCount,
    // refusedSends, reorderedCount, reorderedBytes: unchanged signatures and contracts. unwrap's
    // \detail gains one sentence: an ack it consumes behaves as onReliableAck.
};
```

### Blast radius

- `src/unbound/net/reliable_stream.hpp` (`//src/unbound/net:reliable_stream`): 65 reverse dependencies (`bazel query 'rdeps(//..., //src/unbound/net:reliable_stream)' | wc -l`). Removing `resend_interval_ticks` breaks every listed site at once, so the header change, the `.cpp` and every migration are one commit (step 1); nothing else goes into that commit.
- No other header changes in this part.
- Size: 10 files (`reliable_stream.hpp`, `reliable_stream.cpp`, `game_host.cpp`, `client_session.cpp`, `stress_client.hpp`, `reliable_stream_test.cc`, `net_session_test.cc`, `client_actions_smoke_test.cc`, `controls_batch_smoke_test.cc`, `moving_fire_smoke_test.cc`); module `net` plus one-line edits in `server`, `session`, `tests/stress`. About 60-80 coder turns.

### Derived data

None changes, and each must be shown unchanged:
- Kernel identity: no file under `src/unbound/physics/`, `unbound/` sim headers or `src/unbound/server/game_server.*` changes; `bazel test //src/unbound/physics:kernel_identity_test` passes without touching its expected hashes.
- Wire: no `MessageType`, encoder or decoder changes; `src/unbound/net/messages.{hpp,cpp}` and `unbound/common/game_version.hpp` are not in the diff (`git diff --stat main...HEAD`), so `k_game_version` and the envelope and ack layouts are unchanged. `k_live_game_events_max_bytes` (derived from the 9-byte envelope header) is unchanged.
- Snapshot format and replays: `src/unbound/sync/` and `src/unbound/replay/` are not in the diff; replays record inner datagrams after unwrap, so the stream's timing does not reach them.
- Golden tests: none touch resend timing.

## Acceptance criteria

- `ReliableStreamConfig` has no `resend_interval_ticks`; it has `initial_rto_ticks`, `min_rto_ticks`, `max_rto_ticks`, `early_resend_offsets` and `max_resends_per_drain` with the defaults 20, 3, 100, empty, 16.
- No positional `ReliableStreamConfig` initialiser remains in the tree: `grep -rnE 'ReliableStreamConfig( const [A-Za-z_]+)?[{(] *[^.} )]' src tests` is empty (on main today it lists the nine sites above, including the `/*resend_interval_ticks=*/5` forms), and `grep -rn resend_interval src tests` is empty.
- The host joiner stream is built with initial 5, min 3, max 100, no offsets and the default cap; the client and stress client streams resend every tick (initial = min = max = 1, cap 64), as today.
- `rtoTicks()` follows the documented formula: with no sample it is `initial_rto_ticks`; after a constant sample R repeated until rttvar is below 0.5 it is `max(min_rto_ticks, min(max_rto_ticks, ceil(R + 2)))`.
- Two streams over a fixed delay of R ticks each way with no loss, after the sender's first sample, send every payload exactly once.
- An ack retiring a payload that went out more than once feeds no sample.
- Against a peer that never acks, with an empty offset list, the front payload's successive resend intervals are `min(rto << k, max_rto_ticks)` for k = 0, 1, 2, 3, 3, 3, ... (with the defaults and no sample: 20, 40, 80, 100, 100, ...); a single ack that retires a payload brings the next interval back to rto.
- A payload with offsets {o1, ..., on} that is never acked goes out at age 0, exactly once at each offset (even with drains at every tick), and afterwards only by the timeout.
- With 40 payloads due for timeout resends and a cap of 16, one call sends 16 timeout resends plus every first send and every due early copy.
- A front payload lost with later payloads delivered and acked is fast-retransmitted once when its age exceeds `srtt + max(2, rttvar)`, never twice, and not at all while no ack arrived after the next payload went out.
- `drainAck` returns the owed ack and no payload; the following `drainOutgoing` sends the first sends.
- `reset()` empties the estimate (`rttEstimate()` nullopt, `rtoTicks() == initial_rto_ticks`).
- `bazel test //...` passes, including every migrated suite with its assertions unchanged; `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

All in `src/unbound/net/reliable_stream_test.cc` (the tester adds; the coder only migrates existing ones):
- `addRttSample` / `rttEstimate` / `rtoTicks`:
  - no sample: nullopt and `initial_rto_ticks`;
  - first sample R: srtt R, rttvar R/2, rto `clamp(ceil(R + max(2, 2R)))`;
  - two samples: the documented update order (rttvar from the old srtt);
  - convergence: 50 equal samples give srtt within 0.01 of R and rto `ceil(R + 2)` clamped;
  - clamps: a sample above `max_rto_ticks` counts as `max_rto_ticks`; a negative sample counts as 0; rto never below `min_rto_ticks` or above `max_rto_ticks`.
- Karn: (a) one payload sent once and acked at tick t feeds `t - first_send` at the next clocked call; (b) a payload resent before its ack feeds nothing; (c) a cumulative ack retiring one clean and one resent payload feeds nothing; (d) the sample is taken by `drainAck` as by `drainOutgoing`.
- Exactly once: sender and receiver over a fixed R-tick delay queue, lossless, 300 ticks, a payload per tick, sender seeded with `addRttSample(2R)` (or warmed up): every payload's seq is seen on the wire once.
- Backoff: never-acking peer, empty offsets, no sample (so rto is `initial_rto_ticks`), N payloads (N at most the cap) queued and drained at tick 0 and nothing sent afterwards, drains every tick: every payload's successive resend intervals are `min(rto << k, max_rto_ticks)` for k = 0, 1, 2, 3, 3, ... (rto 20: resends at ages 20, 60, 140, 240, 340; rto 4: 4, 12, 28, 60, 92); so the resends per window fall from window to window until the ceiling. One ack that retires the front resets the next interval of the rest to rto.
- Early schedule: offsets {1, 2, 4} with drains every tick and no ack: sends at ages 0, 1, 2, 4, then at `4 + rto` (first timeout); with drains only at ticks 0 and 3: one copy at 3, then the next at 4; an ack between offsets stops every later copy; three consecutive lost copies still deliver in order.
- Cap: timeout resends capped, first sends and early copies uncapped in the same call; the ack still goes out.
- Fast retransmit: estimate with rttvar above 1 tick (feed alternating samples such as 6 and 14), front lost, next payload delivered and acked: exactly one extra copy of the front once its age exceeds `srtt + max(2, rttvar)`, before rto; no copy when no ack arrived after the next payload's first send; never a second fast copy; a payload with early offsets left is never fast-retransmitted; reordering alone (the front delayed so that it arrives, and its ack returns, before its age reaches `srtt + max(2, rttvar)`, while the next payload's non-advancing ack came first) sends no fast copy.
- Karn hold: a clean ack followed, before the next clocked call, by an ack that retires a resent payload still feeds the clean ack's sample.
- `reset()` clears estimate and shift.
- Existing loss/reorder/both-directions/mid-session/cap/outbox/window tests stay as behavioural checks (delivered exactly once, in order).
- Smoke scenario: the migrated `client_actions_smoke_test` (a real `GameHost`, whose joiner stream now uses initial 5, min 3, max 100, and a joiner stream pinned at 1 tick, over 30 % loss) and `net_session_test` (pinned at 5 ticks, 25 % loss) still deliver every event and action exactly once in order, with their assertions unchanged.
- Do not test: the default numbers themselves (20, 3, 100, 16), the host constants, `k_reliable_rto_granularity_ticks`' value beyond the formula, wall-clock behaviour.

## Playtest steps

None for this part alone: the client keeps today's timing and the host change is measured after part b (P-NET-51).

## Sequencing

1. One commit: `reliable_stream.hpp/.cpp` new config, `Pending` fields, estimator, Karn, backoff, early schedule, fast retransmit, `drainAck`, `reset`; and every migration listed in Design (production one-liners and the five test files). This is the shared-header step; the tree must build and `bazel test //src/unbound/net/... //src/unbound/server/... //src/unbound/session/... //tests/stress/...` must pass after it.
2. Doxygen pass on `reliable_stream.hpp` so the API sketch above is in the header verbatim (may be folded into step 1).
3. `tools/run_tests.sh` and the three merge-gate scripts.

Parallel: none with b or c (both build on this). Its only overlap with the other netcode plans (own-shot feedback, own reconcile, correction blending) is the one config line in `client_session.cpp:471-476`, a trivial rebase either way.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric premise; derived data listed (none changes).
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared-header edit is a step of its own; 10 files.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
