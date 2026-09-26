#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/net/reliable_events.hpp"
#include "src/unbound/physics/explosion.hpp"

namespace unbound {

/// \brief Renders REMOTE explosions from the reliable k_explosion event channel at full rate,
///   replacing the old snapshot-sampled path (removed along with SnapshotInterpolator -- see
///   ISSUES.md): full snapshots land at only k_snapshot_hz/4 (~5 Hz), well below the
///   interpolator's delay budget, so the playback clock parked between frames and every rendered
///   explosion's age froze then jumped.
/// \detail Each k_explosion event becomes exactly ONE Explosion, stamped with the event's own tick
///   (server and client ticks share one clock -- see RemoteProjectileReconstructor, which already
///   stamps spawn_timestamp from the event tick with no rebase) and never touched again until it
///   prunes out; ingest() is the only writer, so a snapshot arriving in between changes nothing.
///
///   NOT owner-filtered (unlike RemoteProjectileReconstructor's own-shot skip): the client's
///   predicted world can produce its own speculative Explosion entries when a local shot
///   detonates in the predicted sim, but runClientThread never publishes them
///   (render_world.explosions is overwritten wholesale by this feed's output, never merged) --
///   so there is no second local source to double up against, and the local player's own
///   confirmed blast is meant to arrive through this same event feed like everyone else's.
class RemoteExplosionFeed {
   public:
    /// Add one Explosion per NEW k_explosion event (deduped by projectile_id -- a retransmit or
    ///   duplicate delivery is a no-op), its `source_weapon` the event's `weapon`. Non-explosion
    ///   events are ignored, and so is a k_explosion event whose weapon has no
    ///   `weapon::Explosion` (only a malformed peer sends one; every `Explosion`'s source weapon
    ///   explodes, see `explosionRadius`).
    void ingest(std::vector<NetGameEvent> const& events);

    /// \brief Drop tracked explosions older than the feed's own retention window (independent of
    ///   -- and deliberately looser than -- the renderer's visual fade, purely a memory bound for
    ///   a long session).
    /// \detail `now_tick` is the caller's own clock; ages are measured directly against it, never
    ///   rebased.
    void prune(TickPoint now_tick);

    [[nodiscard]] std::vector<Explosion> const& explosions() const { return m_explosions; }

    /// Drop everything (reconnect/rejoin adopted a fresh event stream).
    void reset();

   private:
    struct Tracked {
        std::uint64_t projectile_id = 0;
        Explosion explosion;
    };
    void rebuild();

    std::vector<Tracked> m_tracked;
    std::vector<Explosion> m_explosions;  // cache rebuilt on ingest/prune
};

}  // namespace unbound
