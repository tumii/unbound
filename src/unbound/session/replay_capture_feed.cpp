#include "src/unbound/session/replay_capture_feed.hpp"

#include <algorithm>
#include <utility>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief a / b rounded toward negative infinity.
/// \pre b > 0.
std::int64_t floorDiv(std::int64_t a, std::int64_t b) {
    std::int64_t const q = a / b;
    return (a % b != 0 && a < 0) ? q - 1 : q;
}

}  // namespace

ReplayCaptureFeed::ReplayCaptureFeed(replay::ReplayReader reader, std::string file_name,
                                     std::int64_t from_ns, int speed_percent,
                                     std::int64_t epoch_base_ns)
    : m_reader(std::move(reader)),
      m_file_name(std::move(file_name)),
      m_from_ns(from_ns),
      m_speed_percent(speed_percent),
      m_epoch_base_ns(epoch_base_ns),
      m_clock(m_reader.start(), m_reader.end()) {
    m_clock.setSpeed(speed_percent);
}

std::int64_t ReplayCaptureFeed::stampNs(std::int64_t recording_ns) const {
    return m_epoch_base_ns + floorDiv((recording_ns - m_from_ns) * 100, m_speed_percent);
}

std::int64_t ReplayCaptureFeed::gridAtOrBefore(std::int64_t t) const {
    std::int64_t const start = toNanos(m_reader.start());
    std::int64_t const capped = std::min(t, toNanos(m_reader.end()));
    return start + (capped - start) / k_physics_tick_ns * k_physics_tick_ns;
}

void ReplayCaptureFeed::publishPoint(std::int64_t g, SnapshotBuffer<SessionView>* views,
                                     SoundQueue* sounds, SoundSceneQueue* scenes) {
    m_clock.jumpTo(g * ns);
    m_publisher.publish(m_reader, m_clock, false, false, false, m_file_name,
                        stampNs(g - k_physics_tick_ns), &m_builder, sounds, scenes);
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
