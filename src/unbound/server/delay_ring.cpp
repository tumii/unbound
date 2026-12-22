/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/delay_ring.hpp"

#include <algorithm>
#include <exception>
#include <iterator>
#include <numeric>
#include <utility>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"

namespace unbound {

static_assert(k_delay_batch_max_ticks == replay::k_low_period_ticks);

DelayRing::DelayRing(std::int64_t retain_ticks) : m_retain_ticks(retain_ticks) {}

void DelayRing::observe(std::vector<std::byte> const& datagram) {
    MessageType type{};
    try {
        type = messageType(datagram);
    } catch (std::exception const&) {
        return;
    }
    if (!replay::isRecordedMessage(replay::Role::k_server, type)) return;
    m_memory.observeMessage(datagram);
    m_observed.push_back(datagram);
}

void DelayRing::tick(WorldState const& world, WorldPresentation const& presentation,
                     std::uint32_t map_generation) {
    if (m_open && m_open->map_generation != map_generation) closeBatch();
    if (!m_open) openBatch(world, presentation, map_generation);
    for (std::vector<std::byte>& datagram : m_observed) {
        m_open->messages.push_back(
            DelayMessage{.tick_offset = m_open->tick_count, .datagram = std::move(datagram)});
    }
    m_observed.clear();
    ++m_open->tick_count;
    ++m_tick_count;
    if (m_open->tick_count == k_delay_batch_max_ticks) closeBatch();
    dropOldSegments();
}

std::optional<std::uint64_t> DelayRing::startFor(std::int64_t delay_ticks) const {
    auto const newest = std::find_if(m_held.rbegin(), m_held.rend(), [&](HeldBatch const& batch) {
        return batch.key && isDue(batch, delay_ticks);
    });
    if (newest == m_held.rend()) return std::nullopt;
    return m_oldest_number + static_cast<std::uint64_t>(std::distance(newest, m_held.rend()) - 1);
}

std::vector<std::byte> const* DelayRing::dueBatch(std::uint64_t number,
                                                  std::int64_t delay_ticks) const {
    if (number < m_oldest_number || number - m_oldest_number >= m_held.size()) return nullptr;
    HeldBatch const& batch = m_held[static_cast<std::size_t>(number - m_oldest_number)];
    return isDue(batch, delay_ticks) ? &batch.datagram : nullptr;
}

std::int64_t DelayRing::ticksUntilStart(std::int64_t delay_ticks) const {
    std::int64_t const first_last_tick =
        m_held.empty() ? k_delay_batch_max_ticks - 1 : m_held.front().last_tick;
    return std::max<std::int64_t>(0, first_last_tick + delay_ticks + 1 - m_tick_count);
}

std::optional<std::uint64_t> DelayRing::oldest() const {
    if (m_held.empty()) return std::nullopt;
    return m_oldest_number;
}

std::size_t DelayRing::bytes() const {
    return std::accumulate(
        m_held.begin(), m_held.end(), std::size_t{0},
        [](std::size_t sum, HeldBatch const& batch) { return sum + batch.datagram.size(); });
}

bool DelayRing::isDue(HeldBatch const& batch, std::int64_t delay_ticks) const {
    return m_tick_count - 1 - batch.last_tick >= delay_ticks;
}

void DelayRing::openBatch(WorldState const& world, WorldPresentation const& presentation,
                          std::uint32_t map_generation) {
    bool const key = m_map_generation != map_generation ||
                     m_tick_count - m_last_key_tick >= replay::k_keyframe_period_ticks;
    SnapshotRecords records = snapshotRecords(world, k_delay_world_sections, &presentation);
    DelayBatch& batch = m_open.emplace();
    batch.first_tick = static_cast<std::uint64_t>(m_tick_count);
    batch.tick_count = 0;
    batch.map_generation = map_generation;
    batch.key = key;
    batch.world_delta =
        encodeRecordDelta(key ? SnapshotRecords{} : m_records, records, AgentEntryCoding::k_fields);
    if (key) {
        m_last_key_tick = m_tick_count;
        for (std::vector<std::byte>& datagram : m_memory.convergentMessages()) {
            batch.messages.push_back(DelayMessage{.datagram = std::move(datagram)});
        }
    }
    m_records = std::move(records);
    m_map_generation = map_generation;
}

void DelayRing::closeBatch() {
    m_held.push_back(HeldBatch{
        .datagram = encodeDelayBatch(*m_open), .last_tick = m_tick_count - 1, .key = m_open->key});
    m_open.reset();
}

void DelayRing::dropOldSegments() {
    while (!m_held.empty()) {
        auto const next_key = std::find_if(std::next(m_held.begin()), m_held.end(),
                                           [](HeldBatch const& batch) { return batch.key; });
        if (next_key == m_held.end() || !isDue(*next_key, m_retain_ticks)) return;
        m_oldest_number += static_cast<std::uint64_t>(std::distance(m_held.begin(), next_key));
        m_held.erase(m_held.begin(), next_key);
    }
}

}  // namespace unbound
