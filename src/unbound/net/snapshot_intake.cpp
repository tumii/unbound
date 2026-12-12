/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/snapshot_intake.hpp"

#include <stdexcept>
#include <utility>

namespace unbound {

void SnapshotIntake::add(std::vector<std::byte> datagram) {
    SnapshotPartHeader const header = decodeSnapshotPartHeader(datagram);
    if (datagram.size() > k_max_snapshot_part_bytes)
        throw std::runtime_error("SnapshotIntake::add: part too long");
    if (header.map_generation != m_map_generation) return;
    if (m_newest_remembered_ns.has_value() && header.tick_ns <= *m_newest_remembered_ns) return;
    auto const held = m_ticks.find(header.tick_ns);
    if (held != m_ticks.end()) {
        HeldTick& tick = held->second;
        SnapshotPartHeader const& first = tick.header;
        if (header.count != first.count || header.base_tick_ns != first.base_tick_ns ||
            header.rounds_base_tick_ns != first.rounds_base_tick_ns ||
            header.actions_received != first.actions_received ||
            header.uplink_slack_ticks != first.uplink_slack_ticks) {
            throw std::runtime_error("SnapshotIntake::add: part disagrees with its tick");
        }
        if (tick.parts.contains(header.index)) return;
        if (tick.bytes + datagram.size() > k_max_snapshot_tick_bytes)
            throw std::runtime_error("SnapshotIntake::add: tick bytes over the bound");
        tick.bytes += datagram.size();
        tick.parts.emplace(header.index, std::move(datagram));
        return;
    }
    if (m_ticks.size() >= k_max_ticks) {
        if (header.tick_ns < m_ticks.begin()->first) return;
        m_ticks.erase(m_ticks.begin());
        m_complete_decode.reset();
    }
    HeldTick& added = m_ticks[header.tick_ns];
    added.header = header;
    added.bytes = datagram.size();
    added.parts.emplace(header.index, std::move(datagram));
}

std::optional<ReceivedSnapshot> SnapshotIntake::takeNewest(std::int64_t after_ns) {
    std::vector<std::int64_t> candidates;
    for (auto it = m_ticks.rbegin(); it != m_ticks.rend() && it->first > after_ns; ++it)
        candidates.push_back(it->first);
    for (std::int64_t const tick : candidates) {
        HeldTick const& held = m_ticks.at(tick);
        if (!held.parts.contains(0)) continue;
        std::optional<DecodedSnapshot> decoded;
        try {
            decoded = m_baselines.decode(partsOf(held));
        } catch (std::runtime_error const&) {
            m_ticks.erase(tick);
            m_complete_decode.reset();
            continue;
        }
        if (!decoded.has_value()) continue;
        if (decoded->snapshot.complete) {
            m_complete_decode =
                CompleteDecode{tick, held.header.base_tick_ns, held.header.rounds_base_tick_ns,
                               std::move(decoded->records)};
        }
        return std::move(decoded->snapshot);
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
        bool const reuse = m_complete_decode.has_value() &&
                           m_complete_decode->tick_ns == it->first &&
                           (!m_complete_decode->base_tick_ns.has_value() ||
                            m_baselines.holds(*m_complete_decode->base_tick_ns)) &&
                           (!m_complete_decode->rounds_base_tick_ns.has_value() ||
                            m_baselines.holds(*m_complete_decode->rounds_base_tick_ns));
        std::optional<SnapshotRecords> records;
        if (reuse) {
            records = std::move(m_complete_decode->records);
            m_complete_decode.reset();
        } else {
            try {
                std::optional<DecodedSnapshot> decoded = m_baselines.decode(partsOf(it->second));
                if (decoded.has_value()) records = std::move(decoded->records);
            } catch (std::runtime_error const&) {
                records.reset();
            }
        }
        if (records.has_value()) {
            m_baselines.remember(it->first, std::move(*records));
            remembered.push_back(it->first);
            m_newest_remembered_ns = it->first;
        }
        it = m_ticks.erase(it);
    }
    m_complete_decode.reset();
    return remembered;
}

SnapshotBaselines const& SnapshotIntake::baselines() const { return m_baselines; }

std::vector<std::int64_t> SnapshotIntake::heldTicks() const {
    std::vector<std::int64_t> ticks;
    ticks.reserve(m_ticks.size());
    for (auto const& [tick, held] : m_ticks) ticks.push_back(tick);
    return ticks;
}

void SnapshotIntake::setMapGeneration(std::uint32_t generation) {
    if (generation == m_map_generation) return;
    clear();
    m_map_generation = generation;
}

std::uint32_t SnapshotIntake::mapGeneration() const { return m_map_generation; }

void SnapshotIntake::clear() {
    m_ticks.clear();
    m_complete_decode.reset();
    m_baselines.clear();
    m_newest_remembered_ns.reset();
}

std::vector<std::vector<std::byte> const*> SnapshotIntake::partsOf(HeldTick const& held) {
    std::vector<std::vector<std::byte> const*> parts;
    parts.reserve(held.parts.size());
    for (auto const& [index, part] : held.parts) parts.push_back(&part);
    return parts;
}

}  // namespace unbound
