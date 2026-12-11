/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/reliable_stream.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace unbound {

bool ReliableStream::send(std::vector<std::byte> payload) {
    // A full outbox means the peer stopped acking. Refuse the new payload
    // rather than retiring an old one: a seq the receiver never gets would
    // stall its in-order delivery forever, whereas one never minted costs
    // only that message.
    if (m_outbox.size() >= m_config.max_outbox) {
        ++m_refused_sends;
        return false;
    }
    m_outbox.push_back(Pending{.seq = m_next_seq++, .payload = std::move(payload)});
    return true;
}

std::vector<std::vector<std::byte>> ReliableStream::onReliable(
    std::vector<std::byte> const& datagram) {
    ReliableEnvelope envelope = decodeReliable(datagram);
    m_ack_due = true;
    bool const in_window =
        envelope.seq > m_delivered_seq && envelope.seq - m_delivered_seq <= m_config.receive_window;
    bool const next_in_order = envelope.seq == m_delivered_seq + 1;
    bool const fits =
        next_in_order || m_reorder_bytes + envelope.inner.size() <= m_config.max_reorder_bytes;
    if (in_window && fits) {
        std::size_t const bytes = envelope.inner.size();
        if (m_reorder_buffer.try_emplace(envelope.seq, std::move(envelope.inner)).second) {
            m_reorder_bytes += bytes;
        }
    }
    std::vector<std::vector<std::byte>> delivered;
    while (true) {
        auto const it = m_reorder_buffer.find(m_delivered_seq + 1);
        if (it == m_reorder_buffer.end()) break;
        m_reorder_bytes -= it->second.size();
        delivered.push_back(std::move(it->second));
        m_reorder_buffer.erase(it);
        ++m_delivered_seq;
    }
    return delivered;
}

void ReliableStream::onReliableAck(std::vector<std::byte> const& datagram) {
    std::uint64_t const acked_seq = decodeReliableAck(datagram);
    m_ack_untimed = true;
    bool retired_any = false;
    bool all_clean = true;
    std::optional<std::int64_t> newest_first_sent;
    while (!m_outbox.empty() && m_outbox.front().seq <= acked_seq) {
        Pending const& front = m_outbox.front();
        retired_any = true;
        if (front.sends != 1) all_clean = false;
        newest_first_sent = front.first_sent_tick;
        m_outbox.pop_front();
    }
    if (!retired_any) return;
    m_backoff_shift = 0;
    if (all_clean) m_karn_first_sent = newest_first_sent;
}

void ReliableStream::unwrap(std::vector<std::byte> datagram,
                            std::vector<std::vector<std::byte>>* out) {
    switch (messageType(datagram)) {
        case MessageType::k_reliable:
            for (std::vector<std::byte>& inner : onReliable(datagram)) {
                out->push_back(std::move(inner));
            }
            return;
        case MessageType::k_reliable_ack:
            onReliableAck(datagram);
            return;
        default:
            out->push_back(std::move(datagram));
            return;
    }
}

void ReliableStream::timeIngestedAcks(std::int64_t now_ticks) {
    if (m_ack_untimed) {
        m_latest_ack_tick = now_ticks;
        m_ack_untimed = false;
    }
    if (m_karn_first_sent) {
        addRttSample(now_ticks - *m_karn_first_sent);
        m_karn_first_sent.reset();
    }
}

std::vector<std::vector<std::byte>> ReliableStream::drainOutgoing(std::int64_t now_ticks) {
    timeIngestedAcks(now_ticks);
    std::vector<std::int64_t> const& offsets = m_config.early_resend_offsets;
    std::int64_t const timeout = std::min(rtoTicks() << m_backoff_shift, m_config.max_rto_ticks);
    std::optional<std::int64_t> const second_first_sent =
        m_outbox.size() > 1 ? m_outbox[1].first_sent_tick : std::nullopt;
    bool const peer_answering =
        second_first_sent && m_latest_ack_tick && *m_latest_ack_tick > *second_first_sent;
    std::size_t ride_along_below = 0;
    if (m_config.ride_along_expired && !offsets.empty()) {
        for (std::size_t i = 0; i < m_outbox.size(); ++i) {
            Pending const& pending = m_outbox[i];
            bool const first_send = !pending.first_sent_tick;
            bool const early_copy =
                pending.first_sent_tick && pending.next_offset < offsets.size() &&
                now_ticks - *pending.first_sent_tick >= offsets[pending.next_offset];
            if (first_send || early_copy) ride_along_below = i;
        }
    }
    std::vector<std::vector<std::byte>> out;
    std::size_t resends = 0;
    bool front_timed_out = false;
    std::size_t index = 0;
    for (Pending& pending : m_outbox) {
        bool const is_front = index == 0;
        bool const rides_along = index < ride_along_below && pending.last_sent_tick &&
                                 *pending.last_sent_tick < now_ticks;
        ++index;
        bool send_now = false;
        if (!pending.first_sent_tick) {
            pending.first_sent_tick = now_ticks;
            send_now = true;
        } else {
            std::int64_t const age = now_ticks - *pending.first_sent_tick;
            if (pending.next_offset < offsets.size()) {
                if (age < offsets[pending.next_offset]) continue;
                while (pending.next_offset < offsets.size() &&
                       offsets[pending.next_offset] <= age) {
                    ++pending.next_offset;
                }
                send_now = true;
            } else if (is_front && pending.sends == 1 && !pending.fast_resent && m_rtt &&
                       peer_answering &&
                       static_cast<double>(age) >
                           m_rtt->srtt_ticks +
                               std::max(k_reliable_rto_granularity_ticks, m_rtt->rttvar_ticks)) {
                pending.fast_resent = true;
                send_now = true;
            } else if (resends < m_config.max_resends_per_drain) {
                bool const timed_out = now_ticks - *pending.last_sent_tick >= timeout;
                if (timed_out || rides_along) {
                    ++resends;
                    if (is_front && timed_out) front_timed_out = true;
                    send_now = true;
                }
            }
        }
        if (!send_now) continue;
        out.push_back(encodeReliable(pending.seq, pending.payload));
        pending.last_sent_tick = now_ticks;
        ++pending.sends;
    }
    if (front_timed_out) {
        m_backoff_shift = std::min(m_backoff_shift + 1, k_reliable_max_backoff_shift);
    }
    if (m_ack_due) {
        out.push_back(encodeReliableAck(m_delivered_seq));
        m_ack_due = false;
    }
    return out;
}

std::optional<std::vector<std::byte>> ReliableStream::drainAck(std::int64_t now_ticks) {
    timeIngestedAcks(now_ticks);
    if (!m_ack_due) return std::nullopt;
    m_ack_due = false;
    return encodeReliableAck(m_delivered_seq);
}

void ReliableStream::addRttSample(std::int64_t sample_ticks) {
    double const sample =
        static_cast<double>(std::clamp<std::int64_t>(sample_ticks, 0, m_config.max_rto_ticks));
    if (!m_rtt) {
        m_rtt = RttEstimate{.srtt_ticks = sample, .rttvar_ticks = sample / 2.0};
        return;
    }
    m_rtt->rttvar_ticks = 0.75 * m_rtt->rttvar_ticks + 0.25 * std::abs(m_rtt->srtt_ticks - sample);
    m_rtt->srtt_ticks = 0.875 * m_rtt->srtt_ticks + 0.125 * sample;
}

std::int64_t ReliableStream::rtoTicks() const {
    if (!m_rtt) return m_config.initial_rto_ticks;
    double const rto = std::ceil(
        m_rtt->srtt_ticks + std::max(k_reliable_rto_granularity_ticks, 4.0 * m_rtt->rttvar_ticks));
    return std::clamp(static_cast<std::int64_t>(rto), m_config.min_rto_ticks,
                      m_config.max_rto_ticks);
}

std::optional<std::int64_t> ReliableStream::oldestUnackedFirstSent() const {
    if (m_outbox.empty()) return std::nullopt;
    return m_outbox.front().first_sent_tick;
}

std::size_t ReliableStream::outboxRoom() const { return m_config.max_outbox - m_outbox.size(); }

void ReliableStream::reset() {
    m_outbox.clear();
    m_next_seq = 1;
    m_delivered_seq = 0;
    m_reorder_buffer.clear();
    m_reorder_bytes = 0;
    m_ack_due = false;
    m_rtt.reset();
    m_backoff_shift = 0;
    m_karn_first_sent.reset();
    m_ack_untimed = false;
    m_latest_ack_tick.reset();
}

}  // namespace unbound
