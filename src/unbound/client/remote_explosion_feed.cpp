#include "src/unbound/client/remote_explosion_feed.hpp"

#include <algorithm>

#include "src/unbound/physics/projectile.hpp"

namespace unbound {

namespace {
// Purely a memory bound for a long session -- deliberately looser than the
// renderer's own visual fade (k_explosion_visual_lifetime_ns, render/visuals.hpp).
constexpr NanosecondI64 k_retention = 2'000'000'000 * ns;  // 2s
}  // namespace

void RemoteExplosionFeed::ingest(std::vector<NetGameEvent> const& events) {
    bool changed = false;
    for (NetGameEvent const& e : events) {
        if (e.kind != NetEventKind::k_explosion) continue;
        bool const already_tracked =
            std::any_of(m_tracked.begin(), m_tracked.end(),
                        [&](Tracked const& t) { return t.projectile_id == e.projectile_id; });
        if (already_tracked) continue;

        Explosion explosion;
        explosion.position = e.position;
        explosion.radius_mm = yieldPropertiesForWeapon(e.weapon).explosion_radius_mm;
        explosion.source_projectile_kind = weapon::projectile(e.weapon);
        explosion.source_weapon = e.weapon;
        explosion.spawn_timestamp = e.tick;
        explosion.payload = e.payload;
        m_tracked.push_back(Tracked{e.projectile_id, explosion});
        changed = true;
    }
    if (changed) rebuild();
}

void RemoteExplosionFeed::prune(TickPoint now_tick) {
    std::size_t const before = m_tracked.size();
    std::erase_if(m_tracked, [&](Tracked const& t) {
        return toNanos(now_tick) - toNanos(t.explosion.spawn_timestamp) > toNanos(k_retention);
    });
    if (m_tracked.size() != before) rebuild();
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
