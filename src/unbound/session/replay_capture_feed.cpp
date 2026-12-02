/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/replay_capture_feed.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {

ReplayCaptureFeed::ReplayCaptureFeed(replay::ReplayReader reader, std::string file_name,
                                     replay::TimeRemap remap, std::int64_t epoch_base_ns)
    : m_reader(std::move(reader)),
      m_file_name(std::move(file_name)),
      m_remap(std::move(remap)),
      m_epoch_base_ns(epoch_base_ns),
      m_clock(m_reader.start(), m_reader.end()) {
    m_clock.setSpeed(static_cast<int>(std::lround(m_remap.percentAt(m_remap.fromNs()))));
}

ReplayCaptureFeed::ReplayCaptureFeed(replay::ReplayReader reader, std::string file_name,
                                     std::int64_t from_ns, int speed_percent,
                                     std::int64_t epoch_base_ns)
    : ReplayCaptureFeed(std::move(reader), std::move(file_name),
                        replay::TimeRemap({}, from_ns, speed_percent), epoch_base_ns) {}

std::int64_t ReplayCaptureFeed::stampNs(std::int64_t recording_ns) const {
    return m_epoch_base_ns + m_remap.videoNsAt(recording_ns);
}

std::int64_t ReplayCaptureFeed::gridAtOrBefore(std::int64_t t) const {
    std::int64_t const start = toNanos(m_reader.start());
    std::int64_t const capped = std::min(t, toNanos(m_reader.end()));
    return start + (capped - start) / k_physics_tick_ns * k_physics_tick_ns;
}

void ReplayCaptureFeed::publishPoint(std::int64_t g, SnapshotBuffer<SessionView>* views,
                                     SoundQueue* sounds, SoundSceneQueue* scenes) {
    m_clock.setSpeed(static_cast<int>(std::lround(m_remap.percentAt(g))));
    m_clock.jumpTo(g * ns);
    std::int64_t const previous = g - k_physics_tick_ns;
    std::int64_t const now_ns = stampNs(previous);
    SoundQueue staged;
    m_publisher.publish(m_reader, m_clock, false, false, false, m_file_name, now_ns, &m_builder,
                        &staged, scenes);
    double const rate = static_cast<double>(m_clock.percent()) / 100.0;
    for (SoundEvent event : staged.drain()) {
        std::int64_t const recorded =
            previous + std::llround(static_cast<double>(event.play_at_ns - now_ns) * rate);
        event.play_at_ns = stampNs(recorded);
        sounds->push(event);
    }
    m_builder.publish(views);
    m_last_ns = g;
    m_published_any = true;
    ++m_publishes;
}

double ReplayCaptureFeed::showAt(std::int64_t recording_ns, SnapshotBuffer<SessionView>* views,
                                 SoundQueue* sounds, SoundSceneQueue* scenes) {
    std::int64_t const q = recording_ns + k_physics_tick_ns;
    std::int64_t const target = gridAtOrBefore(q);
    if (!m_published_any) {
        if (target - k_physics_tick_ns >= toNanos(m_reader.start())) {
            publishPoint(target - k_physics_tick_ns, views, sounds, scenes);
        }
        publishPoint(target, views, sounds, scenes);
    } else {
        for (std::int64_t g = m_last_ns + k_physics_tick_ns; g <= target; g += k_physics_tick_ns) {
            publishPoint(g, views, sounds, scenes);
        }
    }
    double const fraction =
        static_cast<double>(q - m_last_ns) / static_cast<double>(k_physics_tick_ns);
    return std::clamp(fraction, 0.0, 1.0);
}

std::int64_t ReplayCaptureFeed::publishes() const { return m_publishes; }

}  // namespace unbound
