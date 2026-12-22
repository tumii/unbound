/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/delay_ring.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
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

namespace {

/// \brief How long an observed message is held on to when a batch is over a limit, the class
///   kept longest first.
enum class KeepClass : std::uint8_t { k_one_shot, k_convergent, k_talk };

/// \brief The class of a datagram of `type`: chat and voice lines, the convergent types, the rest.
KeepClass keepClassOf(MessageType type) {
    if (type == MessageType::k_chat_line || type == MessageType::k_voice_line) {
        return KeepClass::k_talk;
    }
    return replay::isConvergentMessage(type) ? KeepClass::k_convergent : KeepClass::k_one_shot;
}

/// \brief The bytes appendVarint writes for `v`.
std::size_t varintBytes(std::size_t v) {
    return (static_cast<std::size_t>(std::bit_width(v | 1U)) + 6) / 7;
}

/// \brief Whether a batch of `message_count` messages encoded in `bytes` bytes meets both limits.
bool withinLimits(std::size_t message_count, std::size_t bytes) {
    return message_count <= k_max_delay_batch_messages && bytes <= k_max_delay_batch_bytes;
}

/// \brief Leaves out messages of `batch` after the first `group_count`, chosen as
///   DelayRing::observe documents, until it meets both limits or none of them is left.
/// \pre group_count <= batch.messages.size(); every later message has a known type.
void cutToLimits(DelayBatch& batch, std::size_t group_count) {
    auto const first_observed = batch.messages.begin() + static_cast<std::ptrdiff_t>(group_count);
    std::vector<DelayMessage> observed(std::make_move_iterator(first_observed),
                                       std::make_move_iterator(batch.messages.end()));
    batch.messages.erase(first_observed, batch.messages.end());
    std::size_t kept_count = group_count;
    std::size_t bytes_without_count = encodeDelayBatch(batch).size() - varintBytes(group_count);
    std::vector<bool> kept(observed.size(), false);
    for (KeepClass const keep_class :
         std::array{KeepClass::k_one_shot, KeepClass::k_convergent, KeepClass::k_talk}) {
        for (std::size_t i = 0; i < observed.size(); ++i) {
            std::vector<std::byte> const& datagram = observed[i].datagram;
            if (keepClassOf(messageType(datagram)) != keep_class) continue;
            std::size_t const bytes_with =
                bytes_without_count + 1 + varintBytes(datagram.size()) + datagram.size();
            if (!withinLimits(kept_count + 1, bytes_with + varintBytes(kept_count + 1))) continue;
            kept[i] = true;
            ++kept_count;
            bytes_without_count = bytes_with;
        }
    }
    for (std::size_t i = 0; i < observed.size(); ++i) {
        if (kept[i]) batch.messages.push_back(std::move(observed[i]));
    }
}

}  // namespace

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

std::optional<std::uint64_t> DelayRing::nextKeyAfter(std::uint64_t number) const {
    std::uint64_t const first = number < m_oldest_number ? 0 : number - m_oldest_number + 1;
    for (std::uint64_t i = first; i < m_held.size(); ++i) {
        if (m_held[static_cast<std::size_t>(i)].key) return m_oldest_number + i;
    }
    return std::nullopt;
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
    SnapshotRecords const no_base;
    SnapshotRecords const& base = key ? no_base : m_records;
    batch.world_delta = encodeRecordDelta(base, records, AgentEntryCoding::k_fields);
    if (key) {
        m_last_key_tick = m_tick_count;
        for (std::vector<std::byte>& datagram : m_memory.convergentMessages()) {
            batch.messages.push_back(DelayMessage{.datagram = std::move(datagram)});
        }
    }
    m_open_group_count = batch.messages.size();
    m_records = std::move(records);
    m_map_generation = map_generation;
}

void DelayRing::closeBatch() {
    std::vector<std::byte> datagram = encodeDelayBatch(*m_open);
    if (!withinLimits(m_open->messages.size(), datagram.size())) {
        cutToLimits(*m_open, m_open_group_count);
        datagram = encodeDelayBatch(*m_open);
    }
    datagram.shrink_to_fit();
    m_held.push_back(HeldBatch{
        .datagram = std::move(datagram), .last_tick = m_tick_count - 1, .key = m_open->key});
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
