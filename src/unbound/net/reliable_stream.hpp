/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/net/messages.hpp"

namespace unbound {

/// \brief The default receive window: how far past the highest contiguous delivered seq an
///   arriving envelope may be and still be buffered.
/// \detail At least the sender's outbox cap (ReliableStreamConfig::max_outbox, 1024 on both
///   ends): an honest sender never has more unacked payloads than that, so its seqs always land
///   inside the window. A seq beyond it can only come from a hostile or broken peer and is dropped
///   (still acked), so the reorder buffer holds at most this many entries.
inline constexpr std::uint64_t k_reliable_receive_window = 1024;

/// \brief The default cap on the summed inner bytes the reorder buffer holds for out-of-order
///   arrivals (256 KiB).
/// \detail Honest reliable traffic in a gap is a handful of small messages, far below it. An
///   out-of-order envelope that would push the total past it is dropped (still acked) and comes
///   back with the sender's next resend; the next in-order envelope is always accepted, so the
///   cap can never stall delivery.
inline constexpr std::size_t k_reliable_max_reorder_bytes = 256 * 1024;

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
    /// \brief The most timeout resends and ride-along copies, together, one clocked call sends.
    /// \detail They go oldest first; a due payload past the cap stays due for the next call, a
    ///   ride-along candidate past it misses the call. First sends, early-schedule copies, the fast
    ///   retransmit and the ack never count against it, so neither a new payload nor a scheduled
    ///   copy is ever held back.
    std::size_t max_resends_per_drain = 16;
    /// \brief Whether a payload past its last early_resend_offsets entry rides along with a
    ///   younger payload's first send or early copy.
    /// \detail True: in a clocked call in which some payload sends its first send or an
    ///   early-schedule copy (drainOutgoing rule 1 or 2), every older unacked payload that has used
    ///   all its offsets, gets no other datagram in this call and has not gone out at this call's
    ///   tick already (in an earlier call with the same `now_ticks`) goes out too (rule 4 (b)),
    ///   oldest first, sharing max_resends_per_drain with the timeout resends. False: such a
    ///   payload goes out only by the fast retransmit or its timeout. With an empty
    ///   early_resend_offsets the flag has no effect.
    bool ride_along_expired = false;
};

/// \brief A payload-agnostic reliable, ordered sub-stream over the unreliable
///   Channel seam, symmetric in both directions: each endpoint owns one instance
///   holding both halves.
/// \detail Sender: every payload gets a monotonic seq and stays in the outbox
///   until the peer's cumulative ack covers it. Receiver: out-of-order arrivals
///   inside the receive window and the reorder byte cap are buffered, duplicates
///   dropped, and payloads delivered in strict send order.
///
///   Payloads are opaque inner datagrams -- in practice a complete message the
///   receiver re-dispatches, so a message becomes reliable by routing it here
///   instead of at the Channel.
class ReliableStream {
   public:
    ReliableStream() = default;
    explicit ReliableStream(ReliableStreamConfig config) : m_config(std::move(config)) {}

    /// \brief Queue one payload for reliable, in-order delivery to the peer.
    /// \detail Returns false, queueing nothing, when the outbox already holds
    ///   ReliableStreamConfig::max_outbox unacked payloads; every such refusal is counted in
    ///   refusedSends.
    bool send(std::vector<std::byte> payload);

    /// \brief Ingest one k_reliable datagram; returns the payloads it completed,
    ///   in send order (empty when it only filled a gap or was a duplicate).
    /// \detail Every envelope makes an ack due. An envelope at or below deliveredSeq is a
    ///   duplicate. One more than receive_window seqs past deliveredSeq is dropped unbuffered.
    ///   An out-of-order one (above deliveredSeq + 1) whose inner bytes would push the reorder
    ///   buffer's total past max_reorder_bytes is dropped unbuffered too; deliveredSeq + 1 itself
    ///   is always taken. Throws like every other decoder on a malformed or mistyped datagram.
    [[nodiscard]] std::vector<std::vector<std::byte>> onReliable(
        std::vector<std::byte> const& datagram);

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
    ///   An ack at or below the newest already retired seq retires nothing. Throws like every
    ///   other decoder on a malformed or mistyped datagram.
    void onReliableAck(std::vector<std::byte> const& datagram);

    /// \brief Route one datagram off the Channel: envelopes and acks are
    ///   consumed here and any inner datagrams they complete are appended to
    ///   `out`; every other datagram is appended unchanged.
    /// \detail The caller then dispatches `out` through its normal message
    ///   switch, so reliable and unreliable arrivals take one path. Inner
    ///   datagrams are never unwrapped again (no nesting). An ack it consumes behaves as
    ///   onReliableAck.
    void unwrap(std::vector<std::byte> datagram, std::vector<std::vector<std::byte>>* out);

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
    ///   4. no offsets left, and either (a) `now_ticks - last send >= min(rtoTicks() << shift,
    ///      max_rto_ticks)` (a timeout resend), or (b) ride_along_expired is set,
    ///      early_resend_offsets is not empty, a payload with a higher seq sends a rule-1 or
    ///      rule-2 datagram in this call, and its own last send is before `now_ticks` (a
    ///      ride-along copy): one copy, while fewer than max_resends_per_drain rule-4 copies went
    ///      out in this call, taken in seq order. A due payload past the cap stays due; a
    ///      ride-along candidate past it misses this call. A call whose rule-4 copies include the
    ///      front payload with its timeout due raises the shift by one, up to
    ///      k_reliable_max_backoff_shift, effective from the next call (every payload in this call
    ///      is judged with the shift the call started with); a ride-along copy of a payload whose
    ///      timeout is not due leaves the shift alone.
    ///   Every datagram sets the payload's last-send tick to `now_ticks` and counts as a send for
    ///   Karn's rule. So a second call with the same `now_ticks` never repeats a payload's
    ///   datagram: its early offsets up to that age are used up (rule 2), its fast retransmit is
    ///   spent (rule 3), its timeout runs from `now_ticks` again (rule 4 (a), the timeout being at
    ///   least 1) and rule 4 (b) skips it; a younger payload's first send in that second call
    ///   still pulls along expired payloads that did not go out in the first. The payload datagrams
    ///   come in seq order; last comes the cumulative ack when one is owed (uncapped). With an
    ///   empty early_resend_offsets, a payload that went out once gets another datagram only at a
    ///   call where its age exceeds `srtt + max(k_reliable_rto_granularity_ticks, rttvar)` (rule 3:
    ///   the front, with an estimate) or reaches `min(rtoTicks() << shift, max_rto_ticks)` (rule
    ///   4), so on a peer whose ack retires every payload before such a call every payload goes out
    ///   exactly once. With ride_along_expired, on a peer that acks every payload before its age
    ///   exceeds the last offset, no ride-along copy is ever sent.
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
    [[nodiscard]] std::optional<RttEstimate> rttEstimate() const { return m_rtt; }

    /// \brief The retransmission timeout before backoff, in ticks.
    /// \detail initial_rto_ticks without an estimate; otherwise
    ///   `clamp(ceil(srtt + max(k_reliable_rto_granularity_ticks, 4 rttvar)), min_rto_ticks,
    ///   max_rto_ticks)`.
    [[nodiscard]] std::int64_t rtoTicks() const;

    /// \brief The tick (as passed to drainOutgoing) the oldest unacked payload first went out.
    /// \detail nullopt when the outbox is empty or its oldest payload has not been drained yet.
    ///   Advances when an ack retires that payload; resends never change it; reset() makes it
    ///   nullopt.
    [[nodiscard]] std::optional<std::int64_t> oldestUnackedFirstSent() const;

    /// \brief How many more payloads send would accept now: max_outbox - unackedCount().
    [[nodiscard]] std::size_t outboxRoom() const;

    /// Highest contiguous seq delivered to the application -- what we ack.
    [[nodiscard]] std::uint64_t deliveredSeq() const { return m_delivered_seq; }
    [[nodiscard]] std::size_t unackedCount() const { return m_outbox.size(); }
    /// \brief Payloads send refused because the outbox was full, since construction (reset keeps
    ///   the count).
    [[nodiscard]] std::uint64_t refusedSends() const { return m_refused_sends; }
    /// \brief Out-of-order payloads held for a gap to fill, and their summed inner bytes.
    [[nodiscard]] std::size_t reorderedCount() const { return m_reorder_buffer.size(); }
    [[nodiscard]] std::size_t reorderedBytes() const { return m_reorder_bytes; }

    /// \brief Drop both halves' state, so a (re)connecting peer never inherits a backlog, a
    ///   sequence number or a round-trip estimate from the previous session.
    /// \detail Also clears the estimate, the backoff shift, a held Karn sample and the ack
    ///   arrival record. refusedSends survives.
    void reset();

   private:
    struct Pending {
        std::uint64_t seq = 0;
        std::vector<std::byte> payload;
        // Tick of the last datagram carrying it; nullopt until it first goes out.
        std::optional<std::int64_t> last_sent_tick;
        // Tick of the first send; nullopt until it first goes out, never changed by a resend.
        std::optional<std::int64_t> first_sent_tick;
        // Datagrams that carried it: first send, early copies, fast retransmit, timeout resends.
        std::uint32_t sends = 0;
        // Index of the next early_resend_offsets entry still to send.
        std::size_t next_offset = 0;
        bool fast_resent = false;
    };

    /// \brief The timing step of every clocked call: the acks ingested since the previous one
    ///   take `now_ticks` as their arrival tick, and a held Karn sample is fed as
    ///   `now_ticks - first-send tick`.
    void timeIngestedAcks(std::int64_t now_ticks);

    ReliableStreamConfig m_config;
    std::deque<Pending> m_outbox;
    std::uint64_t m_next_seq = 1;
    std::uint64_t m_delivered_seq = 0;
    std::map<std::uint64_t, std::vector<std::byte>> m_reorder_buffer;
    std::size_t m_reorder_bytes = 0;
    std::uint64_t m_refused_sends = 0;
    std::optional<RttEstimate> m_rtt;
    int m_backoff_shift = 0;
    // First-send tick of the newest payload the latest clean ack retired, until the next clocked
    // call turns it into a sample.
    std::optional<std::int64_t> m_karn_first_sent;
    // An ack datagram arrived since the previous clocked call.
    bool m_ack_untimed = false;
    // Arrival tick of the latest ack datagram, as timed by a clocked call.
    std::optional<std::int64_t> m_latest_ack_tick;
    // Set by any arriving envelope (including duplicates, so a lost ack heals
    // on the sender's next resend).
    bool m_ack_due = false;
};

}  // namespace unbound
