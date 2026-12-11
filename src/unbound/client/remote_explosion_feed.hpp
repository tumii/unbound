/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/explosion.hpp"

namespace unbound {

/// \brief The distance (mm) within which a server explosion of an already led projectile id is
///   that led blast; farther away it is a different outcome. Shared by the explosion feed
///   (RemoteExplosionFeed::ingest) and the sound lead (LedExplosions, session/sound_feed.hpp).
inline constexpr double k_led_explosion_match_mm = 2'000.0;

/// \brief Every explosion a joined client draws: the server's k_explosion events at full rate,
///   plus the client's own blasts led at their predicted detonation tick (lead()).
/// \detail Each server event becomes at most one Explosion stamped with the event's own tick
///   (server and client ticks share one clock), never touched again until it prunes out.
///   A led blast keeps its predicted stamp and position. When the server's event for it lands
///   within k_led_explosion_match_mm it adds nothing; farther away it adds a second blast. The
///   client session overwrites render_world.explosions with explosions(), so the predicted
///   world's own Explosion entries are never drawn and nothing doubles.
class RemoteExplosionFeed {
   public:
    /// \brief Adds the server's explosions of `events`.
    /// \detail Only k_explosion events whose weapon has a `weapon::Explosion` count; every other
    ///   event, and a k_explosion whose weapon has none (only a malformed peer sends one), is
    ///   ignored. Per counted event, by its projectile_id:
    ///   - already ingested by an earlier event (a retransmit or duplicate): nothing.
    ///   - held only from lead(): when the distance from the led explosion's position to the
    ///     event's position is <= k_led_explosion_match_mm, nothing is added; otherwise one
    ///     Explosion at the event's position, weapon (`source_weapon`) and tick
    ///     (`spawn_timestamp`) is added after the led one, which stays unchanged. Either way the
    ///     id now counts as ingested.
    ///   - not held: one Explosion at the event's position, weapon and tick.
    void ingest(std::vector<NetGameEvent> const& events);

    /// \brief Adds `predicted` as the blast of `projectile_id` before the server's event (a
    ///   joined client's own blast, stamped at its predicted detonation tick).
    /// \detail Ignored when the feed already holds `projectile_id` (led or ingested) or when
    ///   `predicted.source_weapon` has no `weapon::Explosion`. Otherwise appended to explosions()
    ///   exactly as given. prune() and reset() treat it like an ingested entry.
    void lead(std::uint64_t projectile_id, Explosion const& predicted);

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
        bool ingested = false;
    };
    void rebuild();

    std::vector<Tracked> m_tracked;
    std::vector<Explosion> m_explosions;  // cache rebuilt on ingest/lead/prune
};

}  // namespace unbound
