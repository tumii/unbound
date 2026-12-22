/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/remote_explosion_feed.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/client/catch_up_clock.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

namespace {
// Purely a memory bound for a long session -- deliberately looser than the
// renderer's own visual fade (k_explosion_visual_lifetime_ns, render/visuals.hpp).
constexpr NanosecondI64 k_retention = 2'000'000'000 * ns;  // 2s

/// \brief True iff `a` and `b` are at most k_led_explosion_match_mm apart.
bool withinLedMatch(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    double const dx =
        static_cast<double>(toMillimeters(a.x)) - static_cast<double>(toMillimeters(b.x));
    double const dy =
        static_cast<double>(toMillimeters(a.y)) - static_cast<double>(toMillimeters(b.y));
    double const dz =
        static_cast<double>(toMillimeters(a.z)) - static_cast<double>(toMillimeters(b.z));
    return std::sqrt(dx * dx + dy * dy + dz * dz) <= k_led_explosion_match_mm;
}
}  // namespace

void RemoteExplosionFeed::ingest(std::vector<NetGameEvent> const& events) {
    bool changed = false;
    for (NetGameEvent const& e : events) {
        if (e.kind != NetEventKind::k_explosion) continue;
        if (!yieldPropertiesForWeapon(e.weapon).has_explosion) continue;
        bool already_ingested = false;
        bool matches_lead = false;
        for (Tracked& t : m_tracked) {
            if (t.projectile_id != e.projectile_id) continue;
            if (t.ingested) {
                already_ingested = true;
            } else {
                t.ingested = true;
                matches_lead = matches_lead || withinLedMatch(t.explosion.position, e.position);
            }
        }
        if (already_ingested || matches_lead) continue;

        Explosion explosion;
        explosion.position = e.position;
        explosion.source_weapon = e.weapon;
        explosion.spawn_timestamp = e.tick;
        explosion.owner = e.owner;
        explosion.projectile_id = e.projectile_id;
        m_tracked.push_back(Tracked{e.projectile_id, explosion, true});
        changed = true;
    }
    if (changed) rebuild();
}

void RemoteExplosionFeed::lead(std::uint64_t projectile_id, Explosion const& predicted) {
    if (!yieldPropertiesForWeapon(predicted.source_weapon).has_explosion) return;
    bool const held = std::any_of(m_tracked.begin(), m_tracked.end(), [&](Tracked const& t) {
        return t.projectile_id == projectile_id;
    });
    if (held) return;
    Explosion led = predicted;
    led.projectile_id = projectile_id;
    m_tracked.push_back(Tracked{projectile_id, led, false});
    rebuild();
}

void RemoteExplosionFeed::prune(TickPoint now_tick) {
    std::size_t const before = m_tracked.size();
    std::erase_if(m_tracked, [&](Tracked const& t) {
        return toNanos(now_tick) - toNanos(t.explosion.spawn_timestamp) > toNanos(k_retention);
    });
    if (m_tracked.size() != before) rebuild();
}

std::vector<Explosion> RemoteExplosionFeed::presented(TickPoint now,
                                                      std::span<RoundClock const> clocks) {
    for (Tracked& t : m_tracked) {
        for (RoundClock const& c : clocks) {
            if (c.projectile_id == t.projectile_id) t.bound = c.clock;
        }
    }
    std::vector<Explosion> out;
    out.reserve(m_tracked.size());
    for (Tracked& t : m_tracked) {
        if (!t.first_shown.has_value() && t.bound.has_value() &&
            presentedTick(*t.bound, now) < t.explosion.spawn_timestamp) {
            continue;
        }
        if (!t.first_shown.has_value()) t.first_shown = now;
        NanosecondI64 const lag = *t.first_shown - t.explosion.spawn_timestamp;
        Explosion shown = t.explosion;
        shown.spawn_timestamp = now - presentedAge(lag, now - *t.first_shown);
        out.push_back(shown);
    }
    return out;
}

void RemoteExplosionFeed::reset() {
    m_tracked.clear();
    m_explosions.clear();
}

void RemoteExplosionFeed::rebuild() {
    m_explosions.clear();
    m_explosions.reserve(m_tracked.size());
    for (Tracked const& t : m_tracked) {
        m_explosions.push_back(t.explosion);
    }
}

}  // namespace unbound
