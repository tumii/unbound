/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/reader.hpp"

#include <algorithm>
#include <exception>
#include <iterator>
#include <stdexcept>
#include <utility>

#include "src/unbound/replay/interpolate.hpp"
#include "src/unbound/replay/stream_memory.hpp"
#include "src/unbound/sync/serialization.hpp"

namespace unbound::replay {

namespace {

constexpr std::size_t k_cached_segments = 2;
constexpr std::size_t k_viewer_payload_bytes = 8;

/// \brief The message type of `datagram`; nullopt when messageType throws on it.
std::optional<MessageType> typeOf(std::vector<std::byte> const& datagram) {
    try {
        return messageType(datagram);
    } catch (std::exception const&) {
        return std::nullopt;
    }
}

/// \brief The agent id in the first k_viewer_payload_bytes bytes of `payload`, little-endian.
/// \pre payload holds at least k_viewer_payload_bytes bytes.
std::uint64_t viewerFromPayload(std::vector<std::byte> const& payload) {
    std::uint64_t agent_id = 0;
    for (std::size_t i = 0; i < k_viewer_payload_bytes; ++i) {
        agent_id |= static_cast<std::uint64_t>(payload[i]) << (8 * i);
    }
    return agent_id;
}

/// \brief The first entry of the time-sorted `entries` whose time is after `t` (upper bound).
template <typename Entry>
auto afterTime(std::vector<Entry> const& entries, NanosecondI64 t) {
    return std::upper_bound(
        entries.begin(), entries.end(), t,
        [](NanosecondI64 time, Entry const& entry) { return time < entry.time; });
}

/// \brief The first entry of the time-sorted `entries` whose time is not before `t` (lower
///   bound).
template <typename Entry>
auto atOrAfterTime(std::vector<Entry> const& entries, NanosecondI64 t) {
    return std::lower_bound(
        entries.begin(), entries.end(), t,
        [](Entry const& entry, NanosecondI64 time) { return entry.time < time; });
}

}  // namespace

ReplayReader::ReplayReader(DecodedReplay replay) : m_replay(std::move(replay)) {
    for (std::size_t i = 0; i < m_replay.records.size(); ++i) indexRecord(i);
    if (m_worlds.empty()) throw std::runtime_error("replay has no world");
}

ReplayReader::ReplayReader(Header header) : m_replay(DecodedReplay{std::move(header), {}, false}) {}

void ReplayReader::append(std::vector<Record> records) {
    std::size_t const first = m_replay.records.size();
    m_replay.records.insert(m_replay.records.end(), std::make_move_iterator(records.begin()),
                            std::make_move_iterator(records.end()));
    for (std::size_t i = first; i < m_replay.records.size(); ++i) indexRecord(i);
}

void ReplayReader::indexRecord(std::size_t index) {
    Record const& record = m_replay.records[index];
    switch (record.kind) {
        case RecordKind::k_world_key:
            m_segments.push_back({index});
            m_worlds.push_back(WorldEntry{record.time, m_segments.size() - 1, 0});
            m_viewer_events.push_back(ViewerEntry{record.time, std::nullopt});
            break;
        case RecordKind::k_world_delta:
            if (m_segments.empty()) break;
            m_segments.back().push_back(index);
            m_worlds.push_back(
                WorldEntry{record.time, m_segments.size() - 1, m_segments.back().size() - 1});
            break;
        case RecordKind::k_viewer:
            if (record.payload.size() != k_viewer_payload_bytes) break;
            m_viewer_events.push_back(ViewerEntry{record.time, viewerFromPayload(record.payload)});
            break;
        case RecordKind::k_message: {
            std::optional<MessageType> const type = typeOf(record.payload);
            if (!type) break;
            if (isConvergentMessage(*type)) {
                m_convergent[*type].push_back(MessageEntry{record.time, index});
            } else {
                m_one_shots.push_back(MessageEntry{record.time, index});
            }
            break;
        }
        case RecordKind::k_input_key:
        case RecordKind::k_input_delta:
        case RecordKind::k_own_controls:
            break;
    }
}

std::shared_ptr<std::vector<ReplayReader::DecodedWorld> const> ReplayReader::segmentWorlds(
    std::size_t segment) {
    auto const cached =
        std::find_if(m_cache.begin(), m_cache.end(),
                     [segment](CachedSegment const& c) { return c.segment == segment; });
    std::vector<std::size_t> const& records = m_segments[segment];
    if (cached != m_cache.end()) {
        CachedSegment hit = std::move(*cached);
        m_cache.erase(cached);
        for (std::size_t i = hit.worlds->size(); i < records.size(); ++i) {
            std::optional<std::vector<std::byte>> const full =
                hit.chains.feed(m_replay.records[records[i]]);
            DecodedWorld decoded;
            decoded.world = deserializeWorldState(*full, nullptr, &decoded.presentation);
            hit.worlds->push_back(std::move(decoded));
        }
        m_cache.push_back(std::move(hit));
        return m_cache.back().worlds;
    }
    CachedSegment decoded{segment, ChainDecoder{}, std::make_shared<std::vector<DecodedWorld>>()};
    decoded.worlds->reserve(records.size());
    for (std::size_t const record_index : records) {
        std::optional<std::vector<std::byte>> const full =
            decoded.chains.feed(m_replay.records[record_index]);
        DecodedWorld world;
        world.world = deserializeWorldState(*full, nullptr, &world.presentation);
        decoded.worlds->push_back(std::move(world));
    }
    if (m_cache.size() >= k_cached_segments) m_cache.erase(m_cache.begin());
    m_cache.push_back(std::move(decoded));
    return m_cache.back().worlds;
}

ReplayReader::DecodedWorld ReplayReader::decodedOf(std::size_t index) {
    WorldEntry const& entry = m_worlds[index];
    return (*segmentWorlds(entry.segment))[entry.index_in_segment];
}

WorldState ReplayReader::worldOf(std::size_t index) { return decodedOf(index).world; }

std::size_t ReplayReader::recordBefore(NanosecondI64 t) const {
    NanosecondI64 const clamped = std::clamp(t, start(), end());
    auto const after = afterTime(m_worlds, clamped);
    return static_cast<std::size_t>(after - m_worlds.begin()) - 1;
}

WorldPresentation ReplayReader::presentationAt(NanosecondI64 t) {
    return decodedOf(recordBefore(t)).presentation;
}

WorldState ReplayReader::worldAt(NanosecondI64 t) {
    NanosecondI64 const clamped = std::clamp(t, start(), end());
    auto const after = afterTime(m_worlds, clamped);
    auto const a_index = static_cast<std::size_t>(after - m_worlds.begin()) - 1;
    WorldEntry const& a = m_worlds[a_index];
    if (a.time == clamped || after == m_worlds.end()) return worldOf(a_index);
    WorldState const a_world = worldOf(a_index);
    WorldState const b_world = worldOf(a_index + 1);
    double const fraction = static_cast<double>((clamped - a.time).numerical_value_in(ns)) /
                            static_cast<double>((after->time - a.time).numerical_value_in(ns));
    return interpolateWorld(a_world, b_world, fraction);
}

std::vector<std::vector<std::byte>> ReplayReader::convergentAt(NanosecondI64 t) const {
    std::vector<std::vector<std::byte>> out;
    for (auto const& [type, entries] : m_convergent) {
        auto const after = afterTime(entries, t);
        if (after == entries.begin()) continue;
        out.push_back(m_replay.records[std::prev(after)->record].payload);
    }
    return out;
}

std::vector<TimedMessage> ReplayReader::oneShotsBetween(NanosecondI64 from,
                                                        NanosecondI64 to) const {
    std::vector<TimedMessage> out;
    if (from < to) {
        auto const last = afterTime(m_one_shots, to);
        for (auto it = afterTime(m_one_shots, from); it != last; ++it) {
            out.push_back(TimedMessage{it->time, m_replay.records[it->record].payload});
        }
    } else if (to < from) {
        auto const first = atOrAfterTime(m_one_shots, to);
        for (auto it = atOrAfterTime(m_one_shots, from); it != first;) {
            --it;
            out.push_back(TimedMessage{it->time, m_replay.records[it->record].payload});
        }
    }
    return out;
}

std::optional<std::uint64_t> ReplayReader::viewerAt(NanosecondI64 t) const {
    auto const after = afterTime(m_viewer_events, t);
    if (after == m_viewer_events.begin()) return std::nullopt;
    return std::prev(after)->viewer;
}

}  // namespace unbound::replay
