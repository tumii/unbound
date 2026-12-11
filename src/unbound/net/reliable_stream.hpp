/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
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

/// \brief Cadence knobs for one endpoint's reliable sub-stream.
/// \detail Time is counted in whole sim ticks supplied by the caller -- this
///   layer never reads a clock.
struct ReliableStreamConfig {
    /// \brief Ticks an unacked payload waits before it is sent again.
    /// \detail One resend per interval per payload; a lossless transport never
    ///   reaches it.
    std::int64_t resend_interval_ticks = 20;
    /// \brief Hard cap on unacked payloads.
    /// \detail Past it a new payload is refused (send returns false and refusedSends counts it):
    ///   a peer this far behind is gone, not merely lagging, and the outbox must stay bounded.
    std::size_t max_outbox = 1024;
    /// \brief See k_reliable_receive_window; must be at least the peer's max_outbox.
    std::uint64_t receive_window = k_reliable_receive_window;
    /// \brief See k_reliable_max_reorder_bytes.
    std::size_t max_reorder_bytes = k_reliable_max_reorder_bytes;
    /// \brief The most resends one drainOutgoing call sends.
    /// \detail Resends go oldest first; a due payload past the cap stays due for the next call.
    ///   First sends and the ack never count against it, so a new payload is never held back.
    /// \pre At least 1. At 0 nothing is ever resent, so one lost datagram stalls the stream.
    std::size_t max_resends_per_drain = 64;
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
    explicit ReliableStream(ReliableStreamConfig config) : m_config(config) {}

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

    /// Ingest one k_reliable_ack datagram, retiring everything it covers.
    void onReliableAck(std::vector<std::byte> const& datagram);

    /// \brief Route one datagram off the Channel: envelopes and acks are
    ///   consumed here and any inner datagrams they complete are appended to
    ///   `out`; every other datagram is appended unchanged.
    /// \detail The caller then dispatches `out` through its normal message
    ///   switch, so reliable and unreliable arrivals take one path. Inner
    ///   datagrams are never unwrapped again (no nesting).
    void unwrap(std::vector<std::byte> datagram, std::vector<std::vector<std::byte>>* out);

    /// \brief The datagrams to hand to Channel::send this tick: every first send, resends of
    ///   payloads unacked for resend_interval_ticks (oldest first, at most max_resends_per_drain of
    ///   them), and the cumulative ack when one is owed.
    /// \detail `now_ticks` is the caller's monotonic tick count. A payload's first send records
    ///   `now_ticks` as its first-send tick (see oldestUnackedFirstSent); resends do not change it.
    ///   A due resend past the cap is skipped and stays due for the next call.
    [[nodiscard]] std::vector<std::vector<std::byte>> drainOutgoing(std::int64_t now_ticks);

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

    /// \brief Drop both halves' state, so a (re)connecting peer never inherits a
    ///   backlog or a sequence number from the previous session.
    void reset();

   private:
    struct Pending {
        std::uint64_t seq = 0;
        std::vector<std::byte> payload;
        // Tick of the last (re)send; nullopt until it first goes out.
        std::optional<std::int64_t> last_sent_tick;
        // Tick of the first send; nullopt until it first goes out, never changed by a resend.
        std::optional<std::int64_t> first_sent_tick;
    };

    ReliableStreamConfig m_config;
    std::deque<Pending> m_outbox;
    std::uint64_t m_next_seq = 1;
    std::uint64_t m_delivered_seq = 0;
    std::map<std::uint64_t, std::vector<std::byte>> m_reorder_buffer;
    std::size_t m_reorder_bytes = 0;
    std::uint64_t m_refused_sends = 0;
    // Set by any arriving envelope (including duplicates, so a lost ack heals
    // on the sender's next resend).
    bool m_ack_due = false;
};

}  // namespace unbound
