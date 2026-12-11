/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/reliable_stream.hpp"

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
    m_outbox.push_back(Pending{m_next_seq++, std::move(payload), std::nullopt, std::nullopt});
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
    while (!m_outbox.empty() && m_outbox.front().seq <= acked_seq) m_outbox.pop_front();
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

std::vector<std::vector<std::byte>> ReliableStream::drainOutgoing(std::int64_t now_ticks) {
    std::vector<std::vector<std::byte>> out;
    std::size_t resends = 0;
    for (Pending& pending : m_outbox) {
        if (!pending.last_sent_tick) {
            out.push_back(encodeReliable(pending.seq, pending.payload));
            pending.last_sent_tick = now_ticks;
            pending.first_sent_tick = now_ticks;
            continue;
        }
        bool const due = now_ticks - *pending.last_sent_tick >= m_config.resend_interval_ticks;
        if (!due || resends >= m_config.max_resends_per_drain) continue;
        out.push_back(encodeReliable(pending.seq, pending.payload));
        pending.last_sent_tick = now_ticks;
        ++resends;
    }
    if (m_ack_due) {
        out.push_back(encodeReliableAck(m_delivered_seq));
        m_ack_due = false;
    }
    return out;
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
}

}  // namespace unbound
