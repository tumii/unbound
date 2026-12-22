/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/client/catch_up_clock.hpp"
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
/// \detail The client draws presented(now, clocks) and records explosions(): a late blast is
///   drawn from its first frame on the catch-up clock, a warped remote round's blast not before
///   its drawn round reaches it, and the recording keeps the server's (or the predicted) stamp.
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
    ///   Each Explosion it adds carries the event's `owner` and `projectile_id`.
    void ingest(std::vector<NetGameEvent> const& events);

    /// \brief Adds `predicted` as the blast of `projectile_id` before the server's event (a
    ///   joined client's own blast, stamped at its predicted detonation tick).
    /// \detail Ignored when the feed already holds `projectile_id` (led or ingested) or when
    ///   `predicted.source_weapon` has no `weapon::Explosion`. Otherwise a copy is appended to
    ///   explosions(). The stored copy's `projectile_id` is `projectile_id`; every other field is
    ///   `predicted`'s. prune() and reset() treat it like an ingested entry.
    void lead(std::uint64_t projectile_id, Explosion const& predicted);

    /// \brief Drop tracked explosions older than the feed's own retention window (independent of
    ///   -- and deliberately looser than -- the renderer's visual fade, purely a memory bound for
    ///   a long session).
    /// \detail `now_tick` is the caller's own clock; ages are measured directly against it, never
    ///   rebased.
    void prune(TickPoint now_tick);

    [[nodiscard]] std::vector<Explosion> const& explosions() const { return m_explosions; }

    /// \brief The held explosions as they are drawn at `now`, where an explosion of a warped
    ///   remote round waits until its round is drawn at the explosion's tick.
    /// \detail First, every held explosion whose projectile_id appears in `clocks` takes that
    ///   entry's clock as its bound clock (replacing an earlier one; it keeps its last bound clock
    ///   when its id no longer appears). An explosion that no call has returned yet and whose
    ///   bound clock gives `presentedTick(bound, now) <` its true spawn_timestamp is omitted (it
    ///   is not first shown by this call). Every other explosion is returned as one copy, in
    ///   explosions() order, with `spawn_timestamp` set to `now - presentedAge(lag, now -
    ///   first_shown)` (client/catch_up_clock.hpp), where `first_shown` is `now` of the first
    ///   call that returned this explosion and `lag = first_shown - its true spawn_timestamp`.
    /// \detail So a blast first returned with a true age of `lag` is returned at age 0 and catches
    ///   up to its true age within catchUpWindow(lag); one returned on time, or more than
    ///   k_catch_up_max_lag late, keeps its true stamp. A bound explosion is first returned at age
    ///   0 on the first call at which its round's presented tick has reached it; one bound to an
    ///   identity clock, or never bound, behaves exactly as without `clocks`. Empty `clocks`:
    ///   only the first_shown rule. Every field but spawn_timestamp is unchanged. explosions()
    ///   keeps the true stamps, and prune() goes by them. Calls with a `now` earlier than a
    ///   previous call's are not supported (the client tick only advances between resets). Empty
    ///   feed: empty result.
    [[nodiscard]] std::vector<Explosion> presented(TickPoint now,
                                                   std::span<RoundClock const> clocks = {});

    /// Drop everything (reconnect/rejoin adopted a fresh event stream).
    void reset();

   private:
    struct Tracked {
        std::uint64_t projectile_id = 0;
        Explosion explosion;
        bool ingested = false;
        std::optional<TickPoint> first_shown;
        std::optional<CatchUpClock> bound;
    };
    void rebuild();

    std::vector<Tracked> m_tracked;
    std::vector<Explosion> m_explosions;  // cache rebuilt on ingest/lead/prune
};

}  // namespace unbound
