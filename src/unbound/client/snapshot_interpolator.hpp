#pragma once

#include <cstdint>
#include <deque>
#include <vector>

#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/projectile.hpp"

namespace unbound {

// Plays back REMOTE entities (projectiles + explosions from server
// snapshots) smoothly: snapshots arrive at 10-20 Hz while the client renders
// at 100 Hz, so drawing them raw would jump in snapshot-sized steps. Keeps a
// short buffer of recent frames and plays them on a REMOTE RENDER CLOCK
// trailing the newest snapshot by a fixed delay, so there is (almost)
// always a bracketing pair to lerp between. Never extrapolates: if
// snapshots stop, the clock parks at the newest frame and entities freeze.
//
// Time-rebase: the render loop measures entity age against the PREDICTED
// local tick (which runs ahead of the server), so sample() re-stamps
// outgoing timestamps by (local_now - remote_now) -- an explosion's
// rendered age then equals its true remote age. An explosion the remote
// clock hasn't reached yet rebases to the future; the renderer skips
// negative ages, so it appears exactly on time.
//
// Sim-free: a render-side view of authoritative data; never touches
// prediction/reconciliation state.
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

}  // namespace unbound
