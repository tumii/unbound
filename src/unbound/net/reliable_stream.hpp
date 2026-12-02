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

/// \brief Cadence knobs for one endpoint's reliable sub-stream.
/// \detail Time is counted in whole sim ticks supplied by the caller -- this
///   layer never reads a clock.
struct ReliableStreamConfig {
    /// \brief Ticks an unacked payload waits before it is sent again.
    /// \detail One resend per interval per payload; a lossless transport never
    ///   reaches it.
    std::int64_t resend_interval_ticks = 20;
    /// \brief Hard cap on unacked payloads.
    /// \detail Past it the oldest is dropped: a peer this far behind is gone,
    ///   not merely lagging, and the outbox must stay bounded.
    std::size_t max_outbox = 1024;
};

/// \brief A payload-agnostic reliable, ordered sub-stream over the unreliable
///   Channel seam, symmetric in both directions: each endpoint owns one instance
///   holding both halves.
/// \detail Sender: every payload gets a monotonic seq and stays in the outbox
///   until the peer's cumulative ack covers it. Receiver: out-of-order arrivals
///   are buffered, duplicates dropped, and payloads delivered in strict send
///   order.
///
///   Payloads are opaque inner datagrams -- in practice a complete message the
///   receiver re-dispatches, so a message becomes reliable by routing it here
///   instead of at the Channel.
class ReliableStream {
   public:
    ReliableStream() = default;
    explicit ReliableStream(ReliableStreamConfig config) : m_config(config) {}

    /// Queue one payload for reliable, in-order delivery to the peer.
    void send(std::vector<std::byte> payload);

    /// \brief Ingest one k_reliable datagram; returns the payloads it completed,
    ///   in send order (empty when it only filled a gap or was a duplicate).
    /// \detail Throws like every other decoder on a malformed or mistyped
    ///   datagram.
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

    /// \brief The datagrams to hand to Channel::send this tick: first sends,
    ///   resends of anything unacked for resend_interval_ticks, and the
    ///   cumulative ack when one is owed.
    /// \detail `now_ticks` is the caller's monotonic tick count.
    [[nodiscard]] std::vector<std::vector<std::byte>> drainOutgoing(std::int64_t now_ticks);

    /// Highest contiguous seq delivered to the application -- what we ack.
    [[nodiscard]] std::uint64_t deliveredSeq() const { return m_delivered_seq; }
    [[nodiscard]] std::size_t unackedCount() const { return m_outbox.size(); }

    /// \brief Drop both halves' state, so a (re)connecting peer never inherits a
    ///   backlog or a sequence number from the previous session.
    void reset();

   private:
    struct Pending {
        std::uint64_t seq = 0;
        std::vector<std::byte> payload;
        // Tick of the last (re)send; nullopt until it first goes out.
        std::optional<std::int64_t> last_sent_tick;
    };

    ReliableStreamConfig m_config;
    std::deque<Pending> m_outbox;
    std::uint64_t m_next_seq = 1;
    std::uint64_t m_delivered_seq = 0;
    std::map<std::uint64_t, std::vector<std::byte>> m_reorder_buffer;
    // Set by any arriving envelope (including duplicates, so a lost ack heals
    // on the sender's next resend).
    bool m_ack_due = false;
};

}  // namespace unbound
