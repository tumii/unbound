#include "src/unbound/net/snapshot_intake.hpp"

#include <stdexcept>
#include <utility>

namespace unbound {

// ISSUE 26-11-04-11 Snapshot intake holds unbounded part bytes and re-creates forgotten ticks
void SnapshotIntake::add(std::vector<std::byte> datagram) {
    SnapshotPartHeader const header = decodeSnapshotPartHeader(datagram);
    auto const held = m_ticks.find(header.tick_ns);
    if (held != m_ticks.end()) {
        SnapshotPartHeader const& first = held->second.header;
        if (header.count != first.count || header.base_tick_ns != first.base_tick_ns ||
            header.actions_received != first.actions_received) {
            throw std::runtime_error("SnapshotIntake::add: part disagrees with its tick");
        }
        held->second.parts.try_emplace(header.index, std::move(datagram));
        return;
    }
    if (m_ticks.size() >= k_max_ticks) {
        if (header.tick_ns < m_ticks.begin()->first) return;
        m_ticks.erase(m_ticks.begin());
    }
    HeldTick& added = m_ticks[header.tick_ns];
    added.header = header;
    added.parts.emplace(header.index, std::move(datagram));
}

std::optional<ReceivedSnapshot> SnapshotIntake::takeNewest(std::int64_t after_ns) {
    std::vector<std::int64_t> candidates;
    for (auto it = m_ticks.rbegin(); it != m_ticks.rend() && it->first > after_ns; ++it)
        candidates.push_back(it->first);
    for (std::int64_t const tick : candidates) {
        HeldTick const& held = m_ticks.at(tick);
        if (!held.parts.contains(0)) continue;
        std::optional<ReceivedSnapshot> decoded;
        try {
            decoded = m_baselines.decodeParts(partsOf(held));
        } catch (std::runtime_error const&) {
            m_ticks.erase(tick);
            continue;
        }
        if (decoded.has_value()) return decoded;
    }
    return std::nullopt;
}

std::vector<std::int64_t> SnapshotIntake::rememberComplete() {
    std::vector<std::int64_t> remembered;
    for (auto it = m_ticks.begin(); it != m_ticks.end();) {
        if (it->second.parts.size() != it->second.header.count) {
            ++it;
            continue;
        }
        std::optional<ReceivedSnapshot> decoded;
        try {
            decoded = m_baselines.decodeParts(partsOf(it->second));
        } catch (std::runtime_error const&) {
            decoded.reset();
        }
        if (decoded.has_value()) {
            m_baselines.remember(*decoded);
            remembered.push_back(it->first);
        }
        it = m_ticks.erase(it);
    }
    return remembered;
}

SnapshotBaselines const& SnapshotIntake::baselines() const { return m_baselines; }

std::vector<std::int64_t> SnapshotIntake::heldTicks() const {
    std::vector<std::int64_t> ticks;
    ticks.reserve(m_ticks.size());
    for (auto const& [tick, held] : m_ticks) ticks.push_back(tick);
    return ticks;
}

void SnapshotIntake::clear() {
    m_ticks.clear();
    m_baselines.clear();
}

std::vector<std::vector<std::byte>> SnapshotIntake::partsOf(HeldTick const& held) {
    std::vector<std::vector<std::byte>> parts;
    parts.reserve(held.parts.size());
    for (auto const& [index, part] : held.parts) parts.push_back(part);
    return parts;
}

}  // namespace unbound
