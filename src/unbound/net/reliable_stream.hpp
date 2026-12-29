/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_ack.hpp"
#include "src/unbound/net/reliable_bundle.hpp"

namespace unbound {

/// \brief The default receive window: how far past the highest contiguous delivered seq an
///   arriving entry may be and still be buffered.
/// \detail At least the sender's outbox cap (ReliableStreamConfig::max_outbox, 1024 on both
///   ends): an honest sender never queues a seq that many or more past its lowest unacked one, so
///   its seqs always land inside the window. A seq beyond it can only come from a hostile or broken
///   peer and is dropped (an ack is due all the same, and does not name it), so the reorder buffer
///   holds at most this many entries.
inline constexpr std::uint64_t k_reliable_receive_window = 1024;

/// \brief The default cap on the summed entry bytes the reorder buffer holds for out-of-order
///   arrivals (256 KiB).
/// \detail Honest reliable traffic in a gap is a handful of small messages, far below it. An
///   out-of-order entry that would push the total past it is dropped (an ack is due all the
///   same, and does not name it) and comes back with the sender's next resend; the next in-order
///   entry is always accepted, so the cap can never stall delivery.
inline constexpr std::size_t k_reliable_max_reorder_bytes = 256 * 1024;

/// \brief Clock granularity, in ticks, added to the smoothed round trip in the retransmission
///   timeout and in the age at which one later acked seq is enough to call a seq lost
///   (ReliableStream::drainOutgoing rule 3).
/// \detail One tick for the receiver's drain quantization, one for the sender's poll
///   quantization: a steady link's timeout settles at srtt + 2 ticks.
inline constexpr double k_reliable_rto_granularity_ticks = 2.0;

/// \brief After how many later send ticks have been acked a seq counts as lost (RFC 5681's three
///   duplicate acks, counted in ticks because the entries of one tick travel together).
inline constexpr int k_reliable_loss_evidence_ticks = 3;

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
///   Every count below is per seq: a payload takes one seq, a chunked one one per chunk and one
///   more (ReliableStream::send), and a copy is one entry of one seq in one bundle.
/// \pre `1 <= min_rto_ticks <= initial_rto_ticks <= max_rto_ticks`; `early_resend_offsets` is
///   strictly increasing and every entry is at least 1; `max_resends_per_drain >= 1`;
///   `k_reliable_single_payload_overhead_bytes < max_bundle_bytes <=
///   k_reliable_single_payload_overhead_bytes + 8191`. A violated
///   precondition is a programming error: the delivery rules hold and nothing throws, but the
///   resend timing is unspecified.
struct ReliableStreamConfig {
    /// \brief Retransmission timeout, in ticks, until the first round-trip sample.
    std::int64_t initial_rto_ticks = 20;
    /// \brief Floor of the computed timeout.
    std::int64_t min_rto_ticks = 3;
    /// \brief Ceiling of the computed timeout, of the backed-off timeout and of every round-trip
    ///   sample.
    std::int64_t max_rto_ticks = 100;
    /// \brief Ages after its first send, in ticks, at which an unacked seq goes out again
    ///   whatever the timeout. Empty: none.
    /// \detail While a seq has offsets left it gets neither a loss resend (rule 3) nor a timeout
    ///   resend; after its last offset its timeout runs from that copy. Never capped.
    std::vector<std::int64_t> early_resend_offsets;
    /// \brief Hard cap on the span from the lowest unacked seq to the newest queued one (a payload
    ///   takes ReliableStream::chunkCount seqs).
    /// \detail A new payload whose seqs do not fit under it is refused whole (send returns false
    ///   and refusedSends counts it):
    ///   a peer this far behind is gone, not merely lagging, and the outbox must stay bounded.
    std::size_t max_outbox = 1024;
    /// \brief See k_reliable_receive_window; must be at least the peer's max_outbox.
    std::uint64_t receive_window = k_reliable_receive_window;
    /// \brief See k_reliable_max_reorder_bytes.
    std::size_t max_reorder_bytes = k_reliable_max_reorder_bytes;
    /// \brief The most loss resends (rule 3), timeout resends and ride-along copies, together, one
    ///   clocked call sends.
    /// \detail They go oldest first; a lost or due seq past the cap stays so for the next call,
    ///   a ride-along candidate past it misses the call. First sends, early-schedule copies and the
    ///   ack never count against it, so neither a new payload nor a scheduled
    ///   copy is ever held back.
    std::size_t max_resends_per_drain = 16;
    /// \brief Whether a seq past its last early_resend_offsets entry rides along with a
    ///   younger seq's first send or early copy.
    /// \detail True: in a clocked call in which some seq sends its first send or an
    ///   early-schedule copy (drainOutgoing rule 1 or 2), every older unacked seq that has used
    ///   all its offsets, gets no other copy in this call and has not gone out at this call's
    ///   tick already (in an earlier call with the same `now_ticks`) goes out too (rule 4 (b)),
    ///   oldest first, sharing max_resends_per_drain with the loss and timeout resends. False: such
    ///   a seq goes out only by a loss resend or its timeout. With an empty early_resend_offsets
    ///   the flag has no effect.
    bool ride_along_expired = false;
    /// \brief After how many acks in a row without a round-trip sample one is taken from a resent
    ///   seq; 0: never.
    /// \detail Counted are the acks that retire at least one seq and hold no sample by Karn's rule
    ///   (onBundle); one whose newest retired seq was never drained is not counted. The one that
    ///   makes the count reach this value holds the first-send tick of the newest seq it retires as
    ///   its sample, although that seq or another went out again, and the count starts over. Every
    ///   sample, by Karn's rule or through addRttSample, and reset() start it over too. For an end
    ///   that may get no sample from outside the stream: a timeout below the round trip resends
    ///   every seq before its ack, so no ack would ever correct it.
    ///   The sample is the round trip when nothing was lost, and possibly too long after a loss.
    ///   A negative value acts as 0.
    int resent_sample_after_acks = 0;
    /// \brief The most bytes one bundle drainOutgoing or drainAck returns takes.
    /// \detail The default never needs fragmenting by UdpChannel.
    std::size_t max_bundle_bytes = k_max_whole_payload_bytes;
    /// \brief The largest payload send accepts and the largest one onBundle reassembles.
    std::size_t max_payload_bytes = k_max_message_bytes;
    /// \brief Which whole payloads onBundle returns on arrival, ahead of missing earlier ones.
    ///   Null (the default): none, every payload is returned in send order.
    /// \pre Does not throw, and gives the same answer for the same bytes.
    /// \detail Asked only for a non-empty entry without `more` that arrives out of order.
    bool (*unordered)(std::span<std::byte const>) = nullptr;
};

/// \brief A payload-agnostic reliable sub-stream, ordered but for the payloads its config names
///   (ReliableStreamConfig::unordered), over the unreliable Channel seam, symmetric in both
///   directions: each endpoint owns one instance holding both halves.
/// \detail Sender: every payload gets consecutive monotonic seqs (send) and each seq stays in the
///   outbox until the peer acks it: its cumulative ack covers it or its mask names it. Then the
///   seq is never sent again, but it takes outbox room until every earlier one is acked too. The
///   copies one clocked call sends travel packed in k_reliable bundles (net/reliable_bundle.hpp),
///   each carrying this end's ack unit: the stream epoch, the cumulative ack and the mask of what
///   arrived past the gap. Receiver: out-of-order entries inside the receive window and the
///   reorder byte cap are buffered, duplicates dropped, chunks reassembled, and payloads delivered
///   whole in strict send order, except those `unordered` names: they are delivered on arrival.
///
///   Payloads are opaque inner datagrams -- in practice a complete message the
///   receiver re-dispatches, so a message becomes reliable by routing it here
///   instead of at the Channel.
class ReliableStream {
   public:
    ReliableStream() = default;
    /// \brief A stream with `config` and stream epoch `epoch`.
    /// \param epoch The stream epoch every bundle it sends carries and every bundle it accepts must
    ///   carry.
    explicit ReliableStream(ReliableStreamConfig config, std::uint32_t epoch = 0)
        : m_config(std::move(config)), m_epoch(epoch) {}

    /// \brief Queue one payload for reliable delivery to the peer.
    /// \detail The payload takes chunkCount(payload.size()) consecutive seqs. One that fits a chunk
    ///   (max_bundle_bytes - k_reliable_single_payload_overhead_bytes bytes) is one entry without
    ///   `more`. A larger one is cut into chunks of that size, the last holding the rest, all
    ///   flagged `more`, followed by one empty entry without `more` that closes it. So a non-empty
    ///   entry without `more` is always a whole payload. Returns false, queueing nothing and
    ///   counting one in refusedSends, when payload.size() > max_payload_bytes or outboxRoom() is
    ///   below that count.
    bool send(std::vector<std::byte> payload);

    /// \brief The seqs a payload of `payload_bytes` takes: 1 when it fits one chunk (0 bytes
    ///   included), else ceil(payload_bytes / chunk) + 1. Pure.
    [[nodiscard]] std::size_t chunkCount(std::size_t payload_bytes) const;

    /// \brief Ingest one k_reliable datagram; returns the payloads it made deliverable, whole
    ///   (empty when it only filled a gap, carried duplicates or no entries, or was foreign).
    /// \detail A bundle whose epoch differs from epoch() is dropped whole: nothing delivered, no
    ///   ack made due, nothing retired; foreignBundles() counts it.
    ///   Otherwise, first its ack unit is applied, cumulative ack and mask together, as one set.
    ///   That is clock-free; a round-trip sample it holds is fed at the next clocked call
    ///   (drainOutgoing, drainAck or takeAck):
    ///   - It retires every unacked seq up to `ack`, and every seq the mask names that went out at
    ///     least once. Mask bits for any other seq do nothing, and a bit whose seq would pass
    ///     UINT64_MAX names none. A retired seq is never sent again.
    ///   - An ack unit older than one already applied is applied too: what it says stays true.
    ///   - One that retires at least one seq resets the backoff shift to 0 at once.
    ///   - Karn's rule: when every seq it retires went out exactly once (one copy: no early
    ///     copy, no resend), the first-send tick of the newest one, the highest seq it retires, is
    ///     held; the next clocked call feeds `now_ticks - that tick` to the estimator exactly as
    ///     addRttSample would. A later clean ack before that call replaces the held tick. An ack
    ///     that retires a seq never drained, or any resent one, holds nothing of its own and
    ///     leaves a tick already held by an earlier ack in place. With resent_sample_after_acks
    ///     set, an ack that completes a row of that many without a sample holds one all the same
    ///     (see ReliableStreamConfig).
    ///   - The distinct first-send ticks of the seqs retired so far are the evidence
    ///     drainOutgoing's rule 3 uses. A seq retired before it ever went out adds none.
    ///   Then each entry, in bundle order, each judged against the state the earlier ones left:
    ///   - at or below deliveredSeq, buffered already, or returned early already: a duplicate,
    ///     dropped;
    ///   - more than receive_window past deliveredSeq: dropped;
    ///   - deliveredSeq + 1: taken in order, and with it every directly following seq that is
    ///     buffered or was returned early. A payload that was returned early is not returned again;
    ///   - any other seq: when ReliableStreamConfig::unordered is set and true for its bytes, and
    ///     it is non-empty and without `more`, its payload is returned at once and its seq
    ///     remembered. It takes no reorder bytes. Otherwise it is buffered, unless that would push
    ///     the buffered bytes past max_reorder_bytes: then it is dropped.
    ///   The result lists the payloads in the order they became deliverable. Every payload is
    ///   returned at most once. Payloads `unordered` does not name are returned in send order among
    ///   themselves, and none is returned before a payload sent ahead of it, of either kind. With
    ///   `unordered` null, or with no gap, the result is in send order.
    ///   Each seq taken in order advances deliveredSeq and appends its bytes to the pending
    ///   payload; one without `more` completes it, which is returned: a chunked payload is returned
    ///   when its last entry is taken in order. A bundle with at least one entry (duplicates and
    ///   dropped ones included) makes an ack due; one with none never does, so two idle peers never
    ///   trade acks.
    ///   An entry that would grow the pending payload past max_payload_bytes discards that
    ///   payload: nothing is returned for it, and the entries taken after it up to and including
    ///   the first one without `more` (that entry itself when it has no `more`) are discarded too;
    ///   delivery continues with the next payload. Only a broken or hostile peer sends such a
    ///   payload. A seq returned early that is reached while a chunked payload is unfinished
    ///   discards that unfinished payload, and delivery continues with the seq after it; only a
    ///   broken peer sends such a sequence.
    /// \throws std::runtime_error as decodeReliableBundle; a bundle that throws changes nothing.
    [[nodiscard]] std::vector<std::vector<std::byte>> onBundle(
        std::vector<std::byte> const& datagram);

    /// \brief Route one datagram off the Channel: a k_reliable bundle goes to onBundle and the
    ///   payloads it completes are appended to `out`; every other datagram is appended unchanged.
    /// \detail The caller then dispatches `out` through its normal message
    ///   switch, so reliable and unreliable arrivals take one path. Inner
    ///   datagrams are never unwrapped again (no nesting).
    /// \throws std::runtime_error as onBundle for a k_reliable datagram, and as messageType for
    ///   an empty datagram or an unknown type byte.
    void unwrap(std::vector<std::byte> datagram, std::vector<std::vector<std::byte>>* out);

    /// \brief The bundles to hand to Channel::send this tick.
    /// \pre `now_ticks` is at least the value of every earlier drainOutgoing, drainAck or takeAck
    ///   call on this stream since construction or reset(). A smaller value is a programming error:
    ///   no throw, negative ages count as not due, samples clamp to 0.
    /// \detail First a held Karn sample is fed as `now_ticks - first-send tick`. Then each unacked
    ///   seq (a payload or one entry of a chunked one), in seq order, gets at most one copy, by the
    ///   first rule that applies:
    ///   1. never sent: its first send; `now_ticks` becomes its first-send tick (see
    ///      oldestUnackedFirstSent). Uncapped.
    ///   2. early_resend_offsets left and its age `now_ticks - first-send tick` has reached the
    ///      next one: one copy, and every offset not above the age is used up. Uncapped.
    ///   3. no early_resend_offsets left, and it counts as lost. With L its last send tick and n
    ///      the number of distinct ticks above L at which a seq retired by now was first sent, it
    ///      is lost when n >= k_reliable_loss_evidence_ticks, or when n >= 1, rttEstimate() has a
    ///      value and `now_ticks - L > srtt + max(k_reliable_rto_granularity_ticks, rttvar)`. One
    ///      copy, while fewer than max_resends_per_drain copies by rules 3 and 4 went out in this
    ///      call. The copy moves L, so the evidence starts over; a seq can be lost and resent any
    ///      number of times. Leaves the backoff shift alone. Checked before rule 4: when both apply
    ///      the copy counts as rule 3.
    ///   4. no offsets left, and either (a) `now_ticks - last send >= min(rtoTicks() << shift,
    ///      max_rto_ticks)` (a timeout resend), or (b) ride_along_expired is set,
    ///      early_resend_offsets is not empty, a seq above it sends a rule-1 or rule-2 copy in
    ///      this call, and its own last send is before `now_ticks` (a ride-along copy): one copy,
    ///      under the same cap as rule 3. A call whose rule-4 copies include the front seq with its
    ///      timeout due raises the shift by one, up to k_reliable_max_backoff_shift, effective from
    ///      the next call (every seq in this call is judged with the shift the call started with);
    ///      a ride-along copy of a seq whose timeout is not due leaves the shift alone.
    ///   Rules 3 and 4 share max_resends_per_drain, taken in seq order. A lost or due seq past the
    ///   cap stays so for the next call; a ride-along candidate past it misses this call.
    ///   Every copy sets the seq's last-send tick to `now_ticks` and counts as a send for Karn's
    ///   rule. So a second call with the same `now_ticks` never repeats a seq's copy: its early
    ///   offsets up to that age are used up (rule 2), no seq went out after its last copy (rule 3),
    ///   its timeout runs from `now_ticks` again (rule 4 (a), the timeout being at least 1) and
    ///   rule 4 (b) skips it; a younger seq's first send in that second call still pulls along
    ///   expired seqs that did not go out in the first. With an empty early_resend_offsets, on a
    ///   peer whose acks name every seq before its age reaches the timeout (rule 4) or exceeds the
    ///   age threshold of rule 3, and that receives in order, every seq goes out exactly once. With
    ///   ride_along_expired, on a peer that acks every seq before its age exceeds the last offset,
    ///   no ride-along copy is ever sent.
    ///
    ///   Packing: the call's copies, in seq order, fill bundles greedily: a copy joins the open
    ///   bundle when the bundle's encoded size with it stays at most max_bundle_bytes, else it
    ///   opens the next one. Every bundle carries the ack unit: epoch(), deliveredSeq(), and in the
    ///   mask bit i for every seq deliveredSeq() + 2 + i, i below k_reliable_ack_mask_bits, that
    ///   is buffered or was returned early. A seq onBundle dropped (window, byte cap) is not in
    ///   it. The bundles come in seq order of their entries, and every bundle is at most
    ///   max_bundle_bytes. An owed ack is cleared by the first bundle; when an ack is owed and no
    ///   copy goes out, the result is exactly one bundle with no entries; with no copy and no
    ///   owed ack the result is empty. So no call returns both an entry-carrying bundle and an
    ///   entry-less one.
    [[nodiscard]] std::vector<std::vector<std::byte>> drainOutgoing(std::int64_t now_ticks);

    /// \brief The owed ack as one bundle with no entries (the ack unit of drainOutgoing's
    ///   packing), or nullopt when none is owed.
    /// \pre As drainOutgoing's for `now_ticks`.
    /// \detail Feeds a held Karn sample exactly as drainOutgoing does, then returns the bundle and
    ///   clears the debt. Sends no payload copy, first sends included: the next drainOutgoing sends
    ///   them.
    [[nodiscard]] std::optional<std::vector<std::byte>> drainAck(std::int64_t now_ticks);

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

    /// \brief Feed one round-trip sample measured outside the stream (a ping echo, a snapshot
    ///   ack), in the caller's ticks.
    /// \detail The sample is clamped to `[0, max_rto_ticks]`. With no estimate yet:
    ///   `srtt = R`, `rttvar = R / 2`. Otherwise `rttvar = 0.75 rttvar + 0.25 |srtt - R|`, then
    ///   `srtt = 0.875 srtt + 0.125 R`. Starts the count of acks without a sample over
    ///   (ReliableStreamConfig::resent_sample_after_acks). Leaves the backoff shift alone.
    ///   Clock-free.
    void addRttSample(std::int64_t sample_ticks);

    /// \brief The current estimate; nullopt before the first sample and after reset().
    [[nodiscard]] std::optional<RttEstimate> rttEstimate() const { return m_rtt; }

    /// \brief The retransmission timeout before backoff, in ticks.
    /// \detail initial_rto_ticks without an estimate; otherwise
    ///   `clamp(ceil(srtt + max(k_reliable_rto_granularity_ticks, 4 rttvar)), min_rto_ticks,
    ///   max_rto_ticks)`.
    [[nodiscard]] std::int64_t rtoTicks() const;

    /// \brief The tick (as passed to drainOutgoing) the lowest unacked seq first went out.
    /// \detail nullopt when nothing is unacked or that seq has not been drained yet.
    ///   Advances when an ack retires that seq; resends never change it; reset() makes it
    ///   nullopt.
    [[nodiscard]] std::optional<std::int64_t> oldestUnackedFirstSent() const;

    /// \brief How many more seqs send would accept now: max_outbox minus the span from the lowest
    ///   unacked seq to the newest queued one, both included (0 when nothing is unacked).
    /// \detail Seqs the peer named in a mask still count while an earlier one is unacked. So the
    ///   newest seq is never max_outbox or more past the peer's lowest missing one.
    [[nodiscard]] std::size_t outboxRoom() const;

    /// \brief The highest seq up to which every seq has arrived: our cumulative ack. A seq
    ///   returned early past a gap does not count until the gap fills; until then the ack's mask
    ///   names it.
    [[nodiscard]] std::uint64_t deliveredSeq() const { return m_delivered_seq; }
    /// \brief Unacked seqs in the outbox: queued and neither covered by an ack nor named by a mask
    ///   (a payload holds chunkCount of them).
    [[nodiscard]] std::size_t unackedCount() const { return m_unacked; }
    /// \brief Payloads send refused (too large, or their seqs did not fit the outbox), since
    ///   construction (reset keeps the count).
    [[nodiscard]] std::uint64_t refusedSends() const { return m_refused_sends; }
    /// \brief Out-of-order entries held for a gap to fill, and their summed entry bytes. Payloads
    ///   returned early are not among them.
    [[nodiscard]] std::size_t reorderedCount() const { return m_reorder_buffer.size(); }
    [[nodiscard]] std::size_t reorderedBytes() const { return m_reorder_bytes; }
    /// \brief Payloads onBundle returned ahead of a missing earlier seq, since construction (reset
    ///   keeps the count).
    [[nodiscard]] std::uint64_t earlyDeliveredCount() const { return m_early_delivered; }

    /// \brief The epoch this stream sends and accepts.
    [[nodiscard]] std::uint32_t epoch() const { return m_epoch; }
    /// \brief Bundles and ack units (onAck) dropped for another epoch, since construction (reset
    ///   keeps it).
    [[nodiscard]] std::uint64_t foreignBundles() const { return m_foreign_bundles; }

    /// \brief Drop both halves' state, so a (re)connecting peer never inherits a backlog, a
    ///   sequence number or a round-trip estimate from the previous session, and take `epoch`.
    /// \detail Also clears the estimate, the backoff shift, a held Karn sample, the count of acks
    ///   without a sample, the loss evidence, the pending payload, its discard state and the seqs
    ///   returned early. refusedSends, foreignBundles and earlyDeliveredCount survive.
    void reset(std::uint32_t epoch = 0);

   private:
    struct Pending {
        std::uint64_t seq = 0;
        // Its payload, or one chunk of it; empty in the entry that closes a chunked payload and
        // once retired.
        std::vector<std::byte> bytes;
        // The payload continues in seq + 1.
        bool more = false;
        // Tick of the last copy carrying it; nullopt until it first goes out.
        std::optional<std::int64_t> last_sent_tick;
        // Tick of the first send; nullopt until it first goes out, never changed by a resend.
        std::optional<std::int64_t> first_sent_tick;
        // Copies that carried it: first send, early copies, loss and timeout resends, ride-alongs.
        std::uint32_t sends = 0;
        // Index of the next early_resend_offsets entry still to send.
        std::size_t next_offset = 0;
        // Acked by a mask; it stays in the outbox until every earlier seq is acked too.
        bool retired = false;
    };

    /// \brief A received entry waiting in the reorder buffer.
    struct Received {
        std::vector<std::byte> bytes;
        bool more = false;
    };

    /// \brief What onBundle and onAck do with an ack unit of this stream's epoch: retires what
    ///   `unit` names, resets the backoff, holds a Karn sample and notes the evidence of loss, as
    ///   onBundle documents.
    void applyAck(ReliableAck const& unit);

    /// \brief Notes that a seq first sent at `first_sent_tick` was retired: keeps the
    ///   k_reliable_loss_evidence_ticks newest distinct such ticks.
    void noteEvidence(std::int64_t first_sent_tick);

    /// \brief Whether `pending` counts as lost at `now_ticks` by drainOutgoing's rule 3, its
    ///   early offsets and the cap aside.
    /// \pre `pending` went out at least once.
    [[nodiscard]] bool countsAsLost(Pending const& pending, std::int64_t now_ticks) const;

    /// \brief What this end has received, as every bundle it sends states it (drainOutgoing) and
    ///   takeAck returns it.
    [[nodiscard]] ReliableAck ackUnit() const;

    /// \brief Takes every seq that directly follows deliveredSeq and is buffered or was returned
    ///   early, as onBundle documents.
    void takeFollowing(std::vector<std::vector<std::byte>>* delivered);

    /// \brief Appends one in-order entry to the pending payload; a completed payload goes to
    ///   `delivered`, an oversized one is discarded as onBundle documents.
    void takeInOrder(Received received, std::vector<std::vector<std::byte>>* delivered);

    /// \brief The first step of every clocked call: a held Karn sample is fed as
    ///   `now_ticks - first-send tick`.
    void feedHeldSample(std::int64_t now_ticks);

    ReliableStreamConfig m_config;
    std::uint32_t m_epoch = 0;
    // Consecutive seqs from the lowest unacked one to the newest queued one, the retired ones
    // between them included.
    std::deque<Pending> m_outbox;
    // The seqs in m_outbox that are not retired.
    std::size_t m_unacked = 0;
    // The newest distinct first-send ticks among the seqs retired so far, at most
    // k_reliable_loss_evidence_ticks of them.
    std::set<std::int64_t> m_evidence_ticks;
    std::uint64_t m_next_seq = 1;
    std::uint64_t m_delivered_seq = 0;
    std::map<std::uint64_t, Received> m_reorder_buffer;
    std::size_t m_reorder_bytes = 0;
    // Seqs past deliveredSeq whose payload onBundle returned already.
    std::set<std::uint64_t> m_delivered_early;
    std::uint64_t m_early_delivered = 0;
    // The in-order chunks of the payload being reassembled.
    std::vector<std::byte> m_pending_payload;
    // An oversized payload is being discarded until its entry without `more`.
    bool m_discarding = false;
    std::uint64_t m_refused_sends = 0;
    std::uint64_t m_foreign_bundles = 0;
    std::optional<RttEstimate> m_rtt;
    int m_backoff_shift = 0;
    // First-send tick of the newest seq retired by the latest ack that holds a sample, until the
    // next clocked call feeds it.
    std::optional<std::int64_t> m_karn_first_sent;
    // Acks in a row that retired a seq and gave no sample (resent_sample_after_acks).
    int m_unsampled_acks = 0;
    // Set by any arriving bundle with entries (including duplicates, so a lost ack heals
    // on the sender's next resend).
    bool m_ack_due = false;
};

}  // namespace unbound
