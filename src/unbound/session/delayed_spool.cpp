/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/delayed_spool.hpp"

#include <algorithm>
#include <exception>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <utility>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/wire_time.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/byte_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {

namespace {

/// \brief The file name the delayed PlaybackView and the decode log carry.
constexpr char const* k_delayed_stream_name = "delayed";
/// \brief The last tick a batch may start at: half of what an i64 of nanoseconds holds, so times
///   around it never overflow.
constexpr std::uint64_t k_last_first_tick =
    static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max() / k_physics_tick_ns / 2);

/// \brief The recording time of host tick `tick`.
/// \pre tick is at most a few ticks above k_last_first_tick.
NanosecondI64 timeOfTick(std::uint64_t tick) {
    return static_cast<std::int64_t>(tick) * k_physics_tick_ns * ns;
}

/// \brief What `record` counts in DelayedSpool::bytes.
std::size_t keptBytes(replay::Record const& record) {
    return record.payload.size() + k_delay_record_overhead_bytes;
}

/// \brief `clock` with `start` as its start; speed and pause kept.
/// \detail An end before `start` becomes `start`; the position is clamped to the new span.
replay::PlaybackClock withStart(replay::PlaybackClock const& clock, NanosecondI64 start) {
    replay::PlaybackClock moved(start, std::max(start, clock.end()));
    moved.jumpTo(clock.position());
    moved.setSpeed(clock.percent());
    if (clock.paused()) moved.togglePause();
    return moved;
}

}  // namespace

PlayoutHead nextPlayoutHead(PlayoutHead head, NanosecondI64 start, NanosecondI64 end,
                            NanosecondI64 wall) {
    NanosecondI64 const target = std::max(start, end - k_delay_playout_ns);
    NanosecondI64 const behind = target - head.position;
    NanosecondI64 const since_jump = head.since_jump + wall;
    if ((behind > k_delay_resync_ns || -behind > k_delay_resync_ns) &&
        since_jump >= k_delay_resync_interval_ns) {
        return PlayoutHead{.position = target, .since_jump = {}, .jumped = true};
    }
    std::int64_t speed_percent = 100;
    if (behind > k_delay_steer_ns) speed_percent = 105;
    if (-behind > k_delay_steer_ns) speed_percent = 95;
    NanosecondI64 const advance = (wall * speed_percent + 50 * ns) / 100;
    return PlayoutHead{.position = std::clamp(head.position + advance, start, end),
                       .since_jump = since_jump,
                       .jumped = false};
}

std::vector<ChatLineTag> mergedChat(std::vector<ChatLineTag> const& streamed,
                                    std::vector<ChatLineTag> const& live) {
    std::vector<ChatLineTag> merged = streamed;
    merged.insert(merged.end(), live.begin(), live.end());
    std::ranges::stable_sort(merged, {}, &ChatLineTag::received_at_ns);
    if (merged.size() > k_max_chat_backlog) {
        merged.erase(merged.begin(),
                     merged.end() - static_cast<std::ptrdiff_t>(k_max_chat_backlog));
    }
    return merged;
}

void DelayedSpool::reset() {
    m_decoder = DelayWorldDecoder{};
    m_reader.reset();
    m_last_world.clear();
    m_segments.clear();
    m_segment_weight = 0;
    m_bytes = 0;
    m_state = SpoolState{};
    m_mode_changes.reset();
}

void DelayedSpool::startStream(std::uint32_t map_generation, NanosecondI64 time) {
    m_reader.emplace(replay::Header{});
    m_map_generation = map_generation;
    m_last_world.clear();
    m_segments.clear();
    m_segment_weight = 0;
    m_bytes = 0;
    m_head = PlayoutHead{.position = time};
    m_state = SpoolState{};
    m_new_stream = true;
}

void DelayedSpool::feed(DelayBatch const& batch) {
    bool const same_map = m_reader && batch.map_generation == m_map_generation;
    if (batch.first_tick > k_last_first_tick || (!batch.key && !same_map)) return;
    DelayWorldDecoder decoder = m_decoder;
    std::optional<std::vector<std::byte>> world = decoder.feed(batch);
    if (!world) return;
    WorldPresentation presentation;
    WorldState const decoded = deserializeWorldState(*world, nullptr, &presentation);
    if (!isWireTime(toNanos(decoded.tick))) {
        throw std::runtime_error("delayed stream: world tick out of range");
    }
    m_decoder = std::move(decoder);

    NanosecondI64 const time = timeOfTick(batch.first_tick);
    if (!same_map || batch.first_tick < m_next_tick) startStream(batch.map_generation, time);
    m_next_tick = batch.first_tick + batch.tick_count;

    std::vector<replay::Record> records;
    records.reserve(1 + batch.messages.size());
    std::size_t messages_weight = 0;
    for (DelayMessage const& message : batch.messages) {
        messages_weight += message.datagram.size() + k_delay_record_overhead_bytes;
    }
    std::size_t const weight = 2 * world->size() + k_delay_record_overhead_bytes + messages_weight;
    bool const key = batch.key || m_segment_weight + weight > k_delay_segment_max_bytes;
    records.push_back(key ? replay::Record{replay::RecordKind::k_world_key, time, *world}
                          : replay::Record{replay::RecordKind::k_world_delta, time,
                                           encodeByteDelta(m_last_world, *world)});
    for (DelayMessage const& message : batch.messages) {
        records.push_back(replay::Record{replay::RecordKind::k_message,
                                         timeOfTick(batch.first_tick + message.tick_offset),
                                         message.datagram});
    }
    if (key) {
        m_segments.push_back(Segment{.time = time});
        m_segment_weight = 0;
    }
    m_segment_weight += weight;
    for (replay::Record const& record : records) {
        m_segments.back().bytes += keptBytes(record);
        m_bytes += keptBytes(record);
    }
    m_last_world = std::move(*world);
    m_reader->append(std::move(records));
    if (m_bytes > k_delay_spool_max_bytes) dropOldest();
}

void DelayedSpool::dropOldest() {
    while (m_bytes > k_delay_spool_kept_bytes && m_segments.size() > 1) {
        m_bytes -= m_segments.front().bytes;
        m_segments.pop_front();
    }
    m_reader->dropBefore(m_segments.front().time);
    NanosecondI64 const start = m_reader->start();
    m_head.position = std::max(m_head.position, start);
    if (m_state.clock) m_state.clock = withStart(*m_state.clock, start);
    m_jump_pending = true;
}

std::uint32_t DelayedSpool::streamedModeChanges(NanosecondI64 position,
                                                std::int64_t baseline) const {
    for (std::vector<std::byte> const& datagram : m_reader->convergentAt(position)) {
        if (messageType(datagram) != MessageType::k_match_state) continue;
        try {
            std::int64_t const streamed = decodeMatchState(datagram).mode_changes;
            return streamed > baseline ? static_cast<std::uint32_t>(streamed - baseline) : 0;
        } catch (std::exception const&) {
            return 0;
        }
    }
    return 0;
}

void DelayedSpool::publish(SessionView const& live, std::optional<PlaybackCommand> const& command,
                           std::int64_t mode_changes_baseline, NanosecondI64 wall,
                           std::int64_t now_ns, SnapshotBuffer<SessionView>* out,
                           SoundQueue* sounds, SoundSceneQueue* scenes) {
    NanosecondI64 const start = m_reader->start();
    NanosecondI64 const end = m_reader->end();
    bool const watching =
        !live.local.has_body && live.local.bodiless_kind == ui::BodilessKind::k_watching;
    bool const was_rewound = m_state.clock.has_value();
    std::uint64_t const jumps_before = was_rewound ? m_state.clock->jumps() : 0;
    m_head = nextPlayoutHead(m_head, start, end, wall);
    m_state = nextSpoolState(std::move(m_state), command, watching, start, m_head.position, wall);
    bool const rewound = m_state.clock.has_value();
    bool const moved = rewound ? m_state.clock->jumps() != jumps_before : m_head.jumped;
    bool const jumped = m_new_stream || m_jump_pending || rewound != was_rewound || moved;
    if (m_new_stream) {
        m_publisher.reset();
        m_view.resetWorldAbove(live);
    }
    m_new_stream = false;
    m_jump_pending = false;

    replay::PlaybackClock clock = rewound ? *m_state.clock : replay::PlaybackClock(start, end);
    clock.setEnd(end);
    if (!rewound) clock.jumpTo(m_head.position);
    m_publisher.publish(*m_reader, clock, jumped, true, !rewound, k_delayed_stream_name, now_ns,
                        &m_view, sounds, scenes);

    m_mode_changes = std::max(m_mode_changes.value_or(live.local.mode_changes),
                              streamedModeChanges(clock.position(), mode_changes_baseline));
    if (watching) {
        PlaybackView playback = m_view.current().replay_playback;
        playback.end_ns = m_head.position.numerical_value_in(ns);
        m_view.setReplayPlayback(std::move(playback));
        m_view.setForcedTeamMoves(live.local.forced_team_moves);
        m_view.setRespawnRefusals(live.local.respawn_refusals);
    } else {
        m_view.setReplayPlayback(PlaybackView{});
        m_view.setLocalPlayer(live.local);
        m_view.setMatch(live.match);
        m_view.setSession(m_view.current().session, live.team_count);
    }
    m_view.setModeChanges(*m_mode_changes);
    std::vector<ChatLineTag> streamed_chat = *m_view.current().chat;
    // ISSUE 26-12-22-28 A delayed player on a team sees no team chat, its own lines included
    if (!watching) {
        std::erase_if(streamed_chat,
                      [](ChatLineTag const& line) { return line.scope != ChatScope::k_all; });
    }
    m_view.setChat(mergedChat(streamed_chat, *live.chat));
    m_view.setPing(live.ping);
    m_view.setConnectProgress(live.connect);
    m_view.setSessionProfile(live.session_profile);
    m_view.setReplayStatus(live.replay_status);
    m_view.setLocalDeath(live.local_death);
    m_view.setKillCam(live.killcam);
    m_view.setHighlight(live.highlight);
    m_view.setDelay(DelayView{.delayed = live.delay.delayed, .delay_s = live.delay.delay_s});
    m_view.publish(out);
}

}  // namespace unbound
