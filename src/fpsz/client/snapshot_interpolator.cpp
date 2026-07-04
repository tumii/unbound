#include "src/fpsz/client/snapshot_interpolator.hpp"

#include <cmath>
#include <utility>

#include "src/fpsz/core/units.hpp"

namespace fpsz {

namespace {

// Enough for ~1.6s of 20 Hz snapshots -- far beyond any sane interp delay;
// oldest dropped past it so a stalled consumer can't grow the buffer.
constexpr std::size_t k_max_frames = 32;

ExactLength lerpLen(ExactLength a, ExactLength b, double f) {
    double const a_mm = static_cast<double>(toMillimeters(a));
    double const b_mm = static_cast<double>(toMillimeters(b));
    return exactLengthFromMm(std::llround(a_mm + (b_mm - a_mm) * f));
}

Vec3Point<ExactLength> lerpPoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b,
                                 double f) {
    return Vec3Point<ExactLength>{lerpLen(a.x, b.x, f), lerpLen(a.y, b.y, f), lerpLen(a.z, b.z, f)};
}

}  // namespace

SnapshotInterpolator::SnapshotInterpolator(std::int64_t interp_delay_ns)
    : m_delay_ns(interp_delay_ns < 0 ? 0 : interp_delay_ns) {}

void SnapshotInterpolator::onSnapshot(std::int64_t tick_ns,
                                      std::vector<ProjectileState> projectiles,
                                      std::vector<Explosion> explosions) {
    if (!m_frames.empty() && tick_ns <= m_frames.back().tick_ns) return;  // not newer: ignore
    m_frames.push_back(Frame{tick_ns, std::move(projectiles), std::move(explosions)});
    while (m_frames.size() > k_max_frames) m_frames.pop_front();
}

void SnapshotInterpolator::reset() {
    m_frames.clear();
    m_remote_now_ns = -1;
}

void SnapshotInterpolator::sample(std::int64_t local_now_ns, std::int64_t dt_ns,
                                  std::vector<ProjectileState>* out_projectiles,
                                  std::vector<Explosion>* out_explosions) {
    out_projectiles->clear();
    out_explosions->clear();
    if (m_frames.empty()) return;

    // Advance the playback clock, trailing the newest frame by the interp
    // delay. Clamped into the buffered window: never past the newest frame
    // (no extrapolation -- entities freeze if snapshots stop), never before
    // the oldest, and snapped back onto the target after a long stall so
    // playback doesn't spend seconds fast-forwarding.
    std::int64_t const newest_ns = m_frames.back().tick_ns;
    std::int64_t const oldest_ns = m_frames.front().tick_ns;
    std::int64_t const target_ns = newest_ns - m_delay_ns;
    if (m_remote_now_ns < 0) {
        m_remote_now_ns = target_ns;
    } else {
        m_remote_now_ns += dt_ns;
        if (m_remote_now_ns < target_ns - m_delay_ns) m_remote_now_ns = target_ns;  // stalled
    }
    if (m_remote_now_ns > newest_ns) m_remote_now_ns = newest_ns;
    if (m_remote_now_ns < oldest_ns) m_remote_now_ns = oldest_ns;

    // Drop frames that can no longer bracket the playback time (keep the one
    // immediately at/before it).
    while (m_frames.size() >= 2 && m_frames[1].tick_ns <= m_remote_now_ns) m_frames.pop_front();

    Frame const& a = m_frames.front();
    Frame const& b = m_frames.size() >= 2 ? m_frames[1] : m_frames.front();
    double const f = b.tick_ns == a.tick_ns ? 1.0
                                            : static_cast<double>(m_remote_now_ns - a.tick_ns) /
                                                  static_cast<double>(b.tick_ns - a.tick_ns);

    // Everything is re-stamped onto the caller's clock so the render loop's
    // age math (measured against the predicted local tick) reads true remote
    // ages -- see the header.
    std::int64_t const rebase_ns = local_now_ns - m_remote_now_ns;

    // Projectiles: lerp ids present in both frames; a projectile only in the
    // newer frame (fired inside the window) shows at its first known position
    // until playback reaches it; one only in the older frame (despawned inside
    // the window) stays at its last position until playback passes it, unless
    // it already rendered its impact (should_despawn).
    out_projectiles->reserve(b.projectiles.size());
    for (ProjectileState const& pb : b.projectiles) {
        ProjectileState out = pb;
        for (ProjectileState const& pa : a.projectiles) {
            if (pa.id != pb.id) continue;
            out.position = lerpPoint(pa.position, pb.position, f);
            out.prev_position = lerpPoint(pa.prev_position, pb.prev_position, f);
            break;
        }
        out.spawn_timestamp = tickFromNanos(toNanos(out.spawn_timestamp) + rebase_ns);
        out_projectiles->push_back(out);
    }
    if (&a != &b && f < 1.0) {
        for (ProjectileState const& pa : a.projectiles) {
            if (pa.should_despawn) continue;
            bool in_b = false;
            for (ProjectileState const& pb : b.projectiles) {
                if (pb.id == pa.id) {
                    in_b = true;
                    break;
                }
            }
            if (in_b) continue;
            ProjectileState out = pa;
            out.spawn_timestamp = tickFromNanos(toNanos(out.spawn_timestamp) + rebase_ns);
            out_projectiles->push_back(out);
        }
    }

    // Explosions are static (age-only visuals): take the newer frame's set,
    // re-stamped. One spawned inside the window rebases to the local future;
    // the renderer skips negative ages, so it appears exactly on time.
    out_explosions->reserve(b.explosions.size());
    for (Explosion const& e : b.explosions) {
        Explosion out = e;
        out.spawn_timestamp = tickFromNanos(toNanos(out.spawn_timestamp) + rebase_ns);
        out_explosions->push_back(out);
    }
}

}  // namespace fpsz
