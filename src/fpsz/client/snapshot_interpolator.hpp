#pragma once

#include <cstdint>
#include <deque>
#include <vector>

#include "src/fpsz/physics/explosion.hpp"
#include "src/fpsz/physics/projectile.hpp"

namespace fpsz {

// Renders REMOTE entities (projectiles + explosions from server snapshots)
// smoothly between snapshots. Snapshots arrive at 10-20 Hz while the client
// renders at 100 Hz; drawing them raw makes remote projectiles jump in
// snapshot-sized steps. Instead this keeps a short buffer of recent snapshot
// frames and plays them back on a REMOTE RENDER CLOCK that runs a fixed
// interpolation delay behind the newest snapshot -- so there is (almost)
// always a pair of frames bracketing the render time to lerp between: the
// classic interpolation buffer (never extrapolates; if snapshots stop, the
// playback clock parks at the newest frame and the entities freeze).
//
// Time-rebase: the caller's render loop measures entity age against the
// PREDICTED local tick (which runs ~lead ahead of the server). sample()
// therefore re-stamps outgoing timestamps by (local_now - remote_now), so an
// explosion's rendered age equals its true age on the remote timeline --
// fixing the "explosion fades are overstated by the prediction lead" skew.
// (An explosion the remote clock hasn't reached yet rebases to the future;
// the renderer skips negative ages, so it appears exactly on time.)
//
// Sim-free: this is a render-side view of authoritative data. It never
// touches prediction/reconciliation state.
class SnapshotInterpolator {
   public:
    // `interp_delay_ns` is how far the playback clock trails the newest
    // snapshot -- typically 1.5x the snapshot period (jitter margin without
    // adding needless latency).
    explicit SnapshotInterpolator(std::int64_t interp_delay_ns);

    // Feed an applied snapshot's remote entities. Ticks must be fed
    // monotonically (the caller's snapshot path already enforces newest-only);
    // a non-newer tick is ignored.
    void onSnapshot(std::int64_t tick_ns, std::vector<ProjectileState> projectiles,
                    std::vector<Explosion> explosions);

    // Advances the playback clock by `dt_ns` and writes the interpolated
    // remote entities, re-stamped onto the caller's clock (`local_now_ns`).
    // With no frames buffered the outputs are cleared.
    void sample(std::int64_t local_now_ns, std::int64_t dt_ns,
                std::vector<ProjectileState>* out_projectiles,
                std::vector<Explosion>* out_explosions);

    // Drop everything (respawn/rejoin adopted a fresh world).
    void reset();

    // The playback clock's current remote time (-1 before the first sample) --
    // exposed for tests.
    std::int64_t remoteNowNs() const { return m_remote_now_ns; }

   private:
    struct Frame {
        std::int64_t tick_ns = 0;
        std::vector<ProjectileState> projectiles;
        std::vector<Explosion> explosions;
    };

    std::deque<Frame> m_frames;  // ticks strictly increasing, bounded
    std::int64_t m_delay_ns;
    std::int64_t m_remote_now_ns = -1;
};

}  // namespace fpsz
