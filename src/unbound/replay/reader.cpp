/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/reader.hpp"

#include <algorithm>
#include <exception>
#include <iterator>
#include <stdexcept>
#include <utility>
#include <variant>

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

/// \brief The intents of `input` as `ReplayReader::inputsAt` derives them: a deciding entry's
///   intents; for an authored action list, the jump, dash, fire and reload edges of its actions.
PlayerIntents intentsOf(AgentInput const& input) {
    if (auto const* intents = std::get_if<PlayerIntents>(&input.decisions)) return *intents;
    PlayerIntents out;
    for (AgentAction const& action : std::get<std::vector<AgentAction>>(input.decisions)) {
        switch (action.kind) {
            case ActionKind::k_jump:
                out.jump_pressed = true;
                break;
            case ActionKind::k_dash:
                out.dash_pressed = true;
                break;
            case ActionKind::k_fire:
                out.fire_pressed = true;
                break;
            case ActionKind::k_reload:
                out.reload_pressed = true;
                break;
            default:
                break;
        }
    }
    return out;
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

void ReplayReader::dropBefore(NanosecondI64 t) {
    auto const after =
        std::ranges::upper_bound(m_segments, t, {}, [&](std::vector<std::size_t> const& segment) {
            return m_replay.records[segment.front()].time;
        });
    if (after - m_segments.begin() <= 1) return;
    std::size_t const cut = std::prev(after)->front();
    std::vector<std::size_t> restated;
    for (auto const& [type, entries] : m_convergent) {
        auto const from_cut = std::ranges::lower_bound(entries, cut, {}, &MessageEntry::record);
        if (from_cut != entries.begin()) restated.push_back(std::prev(from_cut)->record);
    }
    std::ranges::sort(restated);
    std::vector<Record> kept;
    kept.reserve(restated.size() + m_replay.records.size() - cut);
    for (std::size_t const index : restated) {
        kept.push_back(std::move(m_replay.records[index]));
    }
    std::move(m_replay.records.begin() + static_cast<std::ptrdiff_t>(cut), m_replay.records.end(),
              std::back_inserter(kept));
    m_replay.records = std::move(kept);
    m_worlds.clear();
    m_segments.clear();
    m_convergent.clear();
    m_one_shots.clear();
    m_viewer_events.clear();
    m_cache.clear();
    m_inputs.clear();
    m_input_segments.clear();
    m_input_cache.reset();
    for (std::size_t i = 0; i < m_replay.records.size(); ++i) indexRecord(i);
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
            m_input_segments.push_back({index});
            m_inputs.push_back(InputEntry{record.time, m_input_segments.size() - 1, 0});
            break;
        case RecordKind::k_input_delta:
            if (m_input_segments.empty()) break;
            m_input_segments.back().push_back(index);
            m_inputs.push_back(InputEntry{record.time, m_input_segments.size() - 1,
                                          m_input_segments.back().size() - 1});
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

WorldInput const& ReplayReader::inputOf(std::size_t index) {
    InputEntry const& entry = m_inputs[index];
    if (m_input_cache && m_input_cache->segment == entry.segment &&
        m_input_cache->inputs.size() > entry.index_in_segment) {
        return m_input_cache->inputs[entry.index_in_segment];
    }
    CachedInputSegment work = (m_input_cache && m_input_cache->segment == entry.segment)
                                  ? std::move(*m_input_cache)
                                  : CachedInputSegment{entry.segment, ChainDecoder{}, {}};
    m_input_cache.reset();
    std::vector<std::size_t> const& records = m_input_segments[entry.segment];
    while (work.inputs.size() <= entry.index_in_segment) {
        std::optional<std::vector<std::byte>> const full =
            work.chains.feed(m_replay.records[records[work.inputs.size()]]);
        work.inputs.push_back(deserializeWorldInput(*full));
    }
    m_input_cache.emplace(std::move(work));
    return m_input_cache->inputs[entry.index_in_segment];
}

std::vector<RecordedAgentInput> ReplayReader::inputsAt(NanosecondI64 t, NanosecondI64 edge_hold) {
    std::size_t const a_index = recordBefore(t);
    if (a_index == 0) return {};
    NanosecondI64 const a_time = m_worlds[a_index].time;
    auto const after = afterTime(m_inputs, a_time);
    if (after == m_inputs.begin() || std::prev(after)->time != a_time) return {};
    auto const tick_index = static_cast<std::size_t>(after - m_inputs.begin()) - 1;
    auto const first_held =
        static_cast<std::size_t>(afterTime(m_inputs, a_time - edge_hold) - m_inputs.begin());
    std::size_t const held_end =
        static_cast<std::size_t>(atOrAfterTime(m_inputs, a_time) - m_inputs.begin());
    WorldInput const tick = inputOf(tick_index);
    WorldState const stepped = worldOf(a_index - 1);
    if (stepped.agents.size() != tick.agent_inputs.size()) return {};
    std::vector<PlayerIntents> held(tick.agent_inputs.size());
    for (std::size_t i = first_held; i < held_end; ++i) {
        std::vector<AgentInput> const& entries = inputOf(i).agent_inputs;
        if (entries.size() != held.size()) continue;
        for (std::size_t k = 0; k < entries.size(); ++k) {
            PlayerIntents const edges = intentsOf(entries[k]);
            held[k].jump_pressed = held[k].jump_pressed || edges.jump_pressed;
            held[k].dash_pressed = held[k].dash_pressed || edges.dash_pressed;
            held[k].fire_pressed = held[k].fire_pressed || edges.fire_pressed;
            held[k].reload_pressed = held[k].reload_pressed || edges.reload_pressed;
        }
    }
    std::vector<RecordedAgentInput> out;
    out.reserve(tick.agent_inputs.size());
    for (std::size_t k = 0; k < tick.agent_inputs.size(); ++k) {
        AgentInput const& entry = tick.agent_inputs[k];
        RecordedAgentInput recorded{stepped.agents[k].spawn.agent_id,
                                    PlayerInputState{entry.controls, intentsOf(entry)}};
        PlayerIntents& intents = recorded.input.intents;
        intents.jump_pressed = intents.jump_pressed || held[k].jump_pressed;
        intents.dash_pressed = intents.dash_pressed || held[k].dash_pressed;
        intents.fire_pressed = intents.fire_pressed || held[k].fire_pressed;
        intents.reload_pressed = intents.reload_pressed || held[k].reload_pressed;
        out.push_back(std::move(recorded));
    }
    return out;
}

}  // namespace unbound::replay
