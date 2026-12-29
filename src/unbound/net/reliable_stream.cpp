/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/reliable_stream.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

namespace unbound {

namespace {

/// \brief The bytes appendVarint writes for `v`.
std::size_t varintBytes(std::uint64_t v) {
    std::size_t bytes = 1;
    while (v >= 0x80U) {
        v >>= 7;
        ++bytes;
    }
    return bytes;
}

/// \brief The bytes one entry takes in a bundle whose previous entry has seq `previous_seq` (0
///   for the first entry).
std::size_t entryBytes(std::uint64_t previous_seq, std::uint64_t seq, std::size_t length,
                       bool more) {
    return varintBytes(seq - previous_seq) +
           varintBytes((static_cast<std::uint64_t>(length) << 1) | (more ? 1U : 0U)) + length;
}

/// \brief The bundle without entries that carries `unit`.
ReliableBundle bareBundle(ReliableAck const& unit) {
    return ReliableBundle{
        .epoch = unit.epoch, .ack = unit.ack, .received_mask = unit.received_mask};
}

}  // namespace

bool ReliableStream::send(std::vector<std::byte> payload) {
    // A full outbox means the peer stopped acking. Refuse the new payload
    // rather than retiring an old one: a seq the receiver never gets would
    // stall its in-order delivery forever, whereas one never minted costs
    // only that message.
    std::size_t const count = chunkCount(payload.size());
    if (payload.size() > m_config.max_payload_bytes || outboxRoom() < count) {
        ++m_refused_sends;
        return false;
    }
    m_unacked += count;
    if (count == 1) {
        m_outbox.push_back(Pending{.seq = m_next_seq++, .bytes = std::move(payload)});
        return true;
    }
    std::size_t const chunk = m_config.max_bundle_bytes - k_reliable_single_payload_overhead_bytes;
    for (std::size_t offset = 0; offset < payload.size(); offset += chunk) {
        auto const begin = payload.begin() + static_cast<std::ptrdiff_t>(offset);
        auto const end =
            begin + static_cast<std::ptrdiff_t>(std::min(chunk, payload.size() - offset));
        m_outbox.push_back(Pending{
            .seq = m_next_seq++, .bytes = std::vector<std::byte>(begin, end), .more = true});
    }
    m_outbox.push_back(Pending{.seq = m_next_seq++});
    return true;
}

std::size_t ReliableStream::chunkCount(std::size_t payload_bytes) const {
    std::size_t const chunk = m_config.max_bundle_bytes - k_reliable_single_payload_overhead_bytes;
    return payload_bytes <= chunk ? 1 : (payload_bytes + chunk - 1) / chunk + 1;
}

std::vector<std::vector<std::byte>> ReliableStream::onBundle(
    std::vector<std::byte> const& datagram) {
    ReliableBundle bundle = decodeReliableBundle(datagram);
    if (bundle.epoch != m_epoch) {
        ++m_foreign_bundles;
        return {};
    }
    applyAck(ReliableAck{
        .epoch = bundle.epoch, .ack = bundle.ack, .received_mask = bundle.received_mask});
    if (!bundle.entries.empty()) m_ack_due = true;
    std::vector<std::vector<std::byte>> delivered;
    for (ReliableEntry& entry : bundle.entries) {
        if (entry.seq <= m_delivered_seq || m_reorder_buffer.contains(entry.seq) ||
            m_delivered_early.contains(entry.seq)) {
            continue;
        }
        if (entry.seq - m_delivered_seq > m_config.receive_window) continue;
        Received received{.bytes = std::move(entry.bytes), .more = entry.more};
        if (entry.seq == m_delivered_seq + 1) {
            m_delivered_seq = entry.seq;
            takeInOrder(std::move(received), &delivered);
            takeFollowing(&delivered);
        } else if (m_config.unordered != nullptr && !received.bytes.empty() && !received.more &&
                   m_config.unordered(received.bytes)) {
            m_delivered_early.insert(entry.seq);
            ++m_early_delivered;
            delivered.push_back(std::move(received.bytes));
        } else if (m_reorder_bytes + received.bytes.size() <= m_config.max_reorder_bytes) {
            m_reorder_bytes += received.bytes.size();
            m_reorder_buffer.emplace(entry.seq, std::move(received));
        }
    }
    return delivered;
}

void ReliableStream::takeFollowing(std::vector<std::vector<std::byte>>* delivered) {
    while (true) {
        std::uint64_t const next = m_delivered_seq + 1;
        if (m_delivered_early.erase(next) > 0) {
            m_delivered_seq = next;
            m_pending_payload.clear();
            m_discarding = false;
            continue;
        }
        auto const buffered = m_reorder_buffer.extract(next);
        if (buffered.empty()) return;
        m_delivered_seq = next;
        m_reorder_bytes -= buffered.mapped().bytes.size();
        takeInOrder(std::move(buffered.mapped()), delivered);
    }
}

void ReliableStream::takeInOrder(Received received,
                                 std::vector<std::vector<std::byte>>* delivered) {
    if (m_discarding) {
        if (!received.more) m_discarding = false;
        return;
    }
    if (m_pending_payload.size() + received.bytes.size() > m_config.max_payload_bytes) {
        m_pending_payload.clear();
        m_discarding = received.more;
        return;
    }
    m_pending_payload.insert(m_pending_payload.end(), received.bytes.begin(), received.bytes.end());
    if (received.more) return;
    delivered->push_back(std::move(m_pending_payload));
    m_pending_payload.clear();
}

void ReliableStream::applyAck(ReliableAck const& unit) {
    bool retired_any = false;
    bool all_clean = true;
    std::optional<std::int64_t> newest_first_sent;
    auto const retire = [&](Pending& pending) {
        if (pending.retired) return;
        pending.retired = true;
        pending.bytes = std::vector<std::byte>{};
        --m_unacked;
        retired_any = true;
        if (pending.sends != 1) all_clean = false;
        newest_first_sent = pending.first_sent_tick;
        if (pending.first_sent_tick) noteEvidence(*pending.first_sent_tick);
    };
    while (!m_outbox.empty() && m_outbox.front().seq <= unit.ack) {
        retire(m_outbox.front());
        m_outbox.pop_front();
    }
    for (int bit = 0; bit < k_reliable_ack_mask_bits && !m_outbox.empty(); ++bit) {
        if (((unit.received_mask >> bit) & 1U) == 0) continue;
        std::uint64_t const past_ack = static_cast<std::uint64_t>(bit) + 2;
        if (past_ack > std::numeric_limits<std::uint64_t>::max() - unit.ack) break;
        std::uint64_t const seq = unit.ack + past_ack;
        if (seq < m_outbox.front().seq) continue;
        std::uint64_t const index = seq - m_outbox.front().seq;
        if (index >= m_outbox.size()) break;
        Pending& pending = m_outbox[static_cast<std::size_t>(index)];
        if (pending.first_sent_tick) retire(pending);
    }
    while (!m_outbox.empty() && m_outbox.front().retired) m_outbox.pop_front();
    if (!retired_any) return;
    m_backoff_shift = 0;
    if (all_clean) {
        m_karn_first_sent = newest_first_sent;
        m_unsampled_acks = 0;
    } else if (m_config.resent_sample_after_acks > 0 && newest_first_sent &&
               ++m_unsampled_acks >= m_config.resent_sample_after_acks) {
        m_karn_first_sent = newest_first_sent;
        m_unsampled_acks = 0;
    }
}

void ReliableStream::noteEvidence(std::int64_t first_sent_tick) {
    m_evidence_ticks.insert(first_sent_tick);
    if (m_evidence_ticks.size() > static_cast<std::size_t>(k_reliable_loss_evidence_ticks)) {
        m_evidence_ticks.erase(m_evidence_ticks.begin());
    }
}

bool ReliableStream::countsAsLost(Pending const& pending, std::int64_t now_ticks) const {
    std::int64_t const last_sent = *pending.last_sent_tick;
    if (m_evidence_ticks.empty() || *m_evidence_ticks.rbegin() <= last_sent) return false;
    if (m_evidence_ticks.size() == static_cast<std::size_t>(k_reliable_loss_evidence_ticks) &&
        *m_evidence_ticks.begin() > last_sent) {
        return true;
    }
    return m_rtt &&
           static_cast<double>(now_ticks - last_sent) >
               m_rtt->srtt_ticks + std::max(k_reliable_rto_granularity_ticks, m_rtt->rttvar_ticks);
}

ReliableAck ReliableStream::ackUnit() const {
    ReliableAck unit{.epoch = m_epoch, .ack = m_delivered_seq};
    auto const mark = [&](std::uint64_t seq) {
        std::uint64_t const bit = seq - m_delivered_seq - 2;
        if (bit >= static_cast<std::uint64_t>(k_reliable_ack_mask_bits)) return false;
        unit.received_mask |= std::uint32_t{1} << bit;
        return true;
    };
    for (auto const& [seq, received] : m_reorder_buffer) {
        if (!mark(seq)) break;
    }
    for (std::uint64_t const seq : m_delivered_early) {
        if (!mark(seq)) break;
    }
    return unit;
}

void ReliableStream::unwrap(std::vector<std::byte> datagram,
                            std::vector<std::vector<std::byte>>* out) {
    if (messageType(datagram) != MessageType::k_reliable) {
        out->push_back(std::move(datagram));
        return;
    }
    for (std::vector<std::byte>& inner : onBundle(datagram)) {
        out->push_back(std::move(inner));
    }
}

void ReliableStream::feedHeldSample(std::int64_t now_ticks) {
    if (!m_karn_first_sent) return;
    addRttSample(now_ticks - *m_karn_first_sent);
    m_karn_first_sent.reset();
}

std::vector<std::vector<std::byte>> ReliableStream::drainOutgoing(std::int64_t now_ticks) {
    feedHeldSample(now_ticks);
    std::vector<std::int64_t> const& offsets = m_config.early_resend_offsets;
    std::int64_t const timeout = std::min(rtoTicks() << m_backoff_shift, m_config.max_rto_ticks);
    std::size_t ride_along_below = 0;
    if (m_config.ride_along_expired && !offsets.empty()) {
        for (std::size_t i = 0; i < m_outbox.size(); ++i) {
            Pending const& pending = m_outbox[i];
            if (pending.retired) continue;
            bool const first_send = !pending.first_sent_tick;
            bool const early_copy =
                pending.first_sent_tick && pending.next_offset < offsets.size() &&
                now_ticks - *pending.first_sent_tick >= offsets[pending.next_offset];
            if (first_send || early_copy) ride_along_below = i;
        }
    }
    std::vector<Pending const*> copies;
    std::size_t resends = 0;
    bool front_timed_out = false;
    std::size_t index = 0;
    for (Pending& pending : m_outbox) {
        bool const is_front = index == 0;
        bool const rides_along = index < ride_along_below && pending.last_sent_tick &&
                                 *pending.last_sent_tick < now_ticks;
        ++index;
        if (pending.retired) continue;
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
            } else if (resends < m_config.max_resends_per_drain) {
                bool const lost = countsAsLost(pending, now_ticks);
                bool const timed_out = now_ticks - *pending.last_sent_tick >= timeout;
                if (lost || timed_out || rides_along) {
                    ++resends;
                    if (is_front && timed_out && !lost) front_timed_out = true;
                    send_now = true;
                }
            }
        }
        if (!send_now) continue;
        copies.push_back(&pending);
        pending.last_sent_tick = now_ticks;
        ++pending.sends;
    }
    if (front_timed_out) {
        m_backoff_shift = std::min(m_backoff_shift + 1, k_reliable_max_backoff_shift);
    }
    std::vector<std::vector<std::byte>> out;
    bool const ack_owed = m_ack_due;
    m_ack_due = false;
    ReliableBundle bundle = bareBundle(ackUnit());
    if (copies.empty()) {
        if (ack_owed) out.push_back(encodeReliableBundle(bundle));
        return out;
    }
    std::size_t const fixed_bytes =
        1 + 4 + varintBytes(bundle.ack) + varintBytes(bundle.received_mask);
    std::size_t entries_bytes = 0;
    for (Pending const* copy : copies) {
        std::uint64_t const previous_seq = bundle.entries.empty() ? 0 : bundle.entries.back().seq;
        std::size_t const joined_bytes =
            fixed_bytes + varintBytes(bundle.entries.size() + 1) + entries_bytes +
            entryBytes(previous_seq, copy->seq, copy->bytes.size(), copy->more);
        if (!bundle.entries.empty() && joined_bytes > m_config.max_bundle_bytes) {
            out.push_back(encodeReliableBundle(bundle));
            bundle.entries.clear();
            entries_bytes = 0;
        }
        entries_bytes += entryBytes(bundle.entries.empty() ? 0 : bundle.entries.back().seq,
                                    copy->seq, copy->bytes.size(), copy->more);
        bundle.entries.push_back(
            ReliableEntry{.seq = copy->seq, .more = copy->more, .bytes = copy->bytes});
    }
    out.push_back(encodeReliableBundle(bundle));
    return out;
}

std::optional<std::vector<std::byte>> ReliableStream::drainAck(std::int64_t now_ticks) {
    feedHeldSample(now_ticks);
    if (!m_ack_due) return std::nullopt;
    m_ack_due = false;
    return encodeReliableBundle(bareBundle(ackUnit()));
}

void ReliableStream::onAck(ReliableAck const& unit) {
    if (unit.epoch != m_epoch) {
        ++m_foreign_bundles;
        return;
    }
    applyAck(unit);
}

ReliableAck ReliableStream::takeAck(std::int64_t now_ticks) {
    feedHeldSample(now_ticks);
    m_ack_due = false;
    return ackUnit();
}

void ReliableStream::addRttSample(std::int64_t sample_ticks) {
    m_unsampled_acks = 0;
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

void ReliableStream::reset(std::uint32_t epoch) {
    m_epoch = epoch;
    m_outbox.clear();
    m_unacked = 0;
    m_evidence_ticks.clear();
    m_next_seq = 1;
    m_delivered_seq = 0;
    m_reorder_buffer.clear();
    m_reorder_bytes = 0;
    m_delivered_early.clear();
    m_pending_payload.clear();
    m_discarding = false;
    m_ack_due = false;
    m_rtt.reset();
    m_backoff_shift = 0;
    m_karn_first_sent.reset();
    m_unsampled_acks = 0;
}

}  // namespace unbound
