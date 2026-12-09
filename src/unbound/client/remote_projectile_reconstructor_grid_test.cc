/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The remote projectile reconstructor on katabatic_t2 with two deployables on its highest base
// roof: the same fire events stepped against the map and against a copy whose structure grid is
// cleared publish the same rounds, bounces, detonations and unseen ends on every step.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/structure_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

constexpr std::uint64_t k_local_id = 1;
constexpr std::uint64_t k_remote_id = 7;
constexpr int k_ticks = 100;

Vec3Point<ExactLength> pointMm(double x, double y, double z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)),
                                  exactLengthFromMm(std::llround(y)),
                                  exactLengthFromMm(std::llround(z))};
}

bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

bool sameVelocity(Vec3<ExactSpeed> const& a, Vec3<ExactSpeed> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

weapon::WeaponType discWeapon() {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (weapon::projectile(d.type) == weapon::ProjectileType::k_disc) return d.type;
    }
    return weapon::WeaponType::k_none;
}

/// \brief A k_fire from the remote owner at `tick`, from `from` toward `to` at 40 m/s.
NetGameEvent fireAt(TickPoint tick, std::uint64_t id, Vec3Point<ExactLength> const& from,
                    Vec3Point<ExactLength> const& to) {
    double const dx = static_cast<double>((to.x - from.x).numerical_value_in(mm));
    double const dy = static_cast<double>((to.y - from.y).numerical_value_in(mm));
    double const dz = static_cast<double>((to.z - from.z).numerical_value_in(mm));
    double const len = std::sqrt(dx * dx + dy * dy + dz * dz);
    double const speed = 40000.0;
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tick;
    e.owner = k_remote_id;
    e.projectile_id = id;
    e.weapon = discWeapon();
    e.position = from;
    e.velocity = Vec3<ExactSpeed>{std::llround(dx / len * speed) * mm / s,
                                  std::llround(dy / len * speed) * mm / s,
                                  std::llround(dz / len * speed) * mm / s};
    return e;
}

void expectSameOutputs(RemoteProjectileReconstructor const& a,
                       RemoteProjectileReconstructor const& b, int tick) {
    SCOPED_TRACE(::testing::Message() << "tick " << tick);
    ASSERT_EQ(a.projectiles().size(), b.projectiles().size());
    for (std::size_t i = 0; i < a.projectiles().size(); ++i) {
        ProjectileState const& p = a.projectiles()[i];
        ProjectileState const& q = b.projectiles()[i];
        EXPECT_EQ(p.spawn.id, q.spawn.id);
        EXPECT_TRUE(samePoint(p.live.position, q.live.position)) << "round " << i;
        EXPECT_TRUE(samePoint(p.live.prev_position, q.live.prev_position)) << "round " << i;
        EXPECT_TRUE(sameVelocity(p.live.velocity, q.live.velocity)) << "round " << i;
        EXPECT_EQ(p.live.should_despawn, q.live.should_despawn);
        EXPECT_EQ(p.live.motion, q.live.motion);
        EXPECT_EQ(p.scratch.impact_solid, q.scratch.impact_solid);
        EXPECT_EQ(p.scratch.bounced_this_tick, q.scratch.bounced_this_tick);
    }
    ASSERT_EQ(a.bounces().size(), b.bounces().size());
    for (std::size_t i = 0; i < a.bounces().size(); ++i) {
        BounceEvent const& p = a.bounces()[i];
        BounceEvent const& q = b.bounces()[i];
        EXPECT_TRUE(p.tick == q.tick);
        EXPECT_EQ(p.owner, q.owner);
        EXPECT_EQ(p.projectile_id, q.projectile_id);
        EXPECT_EQ(p.weapon, q.weapon);
        EXPECT_TRUE(samePoint(p.position, q.position));
        EXPECT_TRUE(sameVelocity(p.velocity, q.velocity));
    }
    ASSERT_EQ(a.detonations().size(), b.detonations().size());
    for (std::size_t i = 0; i < a.detonations().size(); ++i) {
        ExplosionEvent const& p = a.detonations()[i];
        ExplosionEvent const& q = b.detonations()[i];
        EXPECT_TRUE(p.tick == q.tick);
        EXPECT_EQ(p.owner, q.owner);
        EXPECT_EQ(p.projectile_id, q.projectile_id);
        EXPECT_EQ(p.weapon, q.weapon);
        EXPECT_TRUE(samePoint(p.position, q.position));
    }
    ASSERT_EQ(a.unseenEnded().size(), b.unseenEnded().size());
    for (std::size_t i = 0; i < a.unseenEnded().size(); ++i) {
        UnseenRemoteRound const& p = a.unseenEnded()[i];
        UnseenRemoteRound const& q = b.unseenEnded()[i];
        EXPECT_EQ(p.id, q.id);
        EXPECT_EQ(p.weapon, q.weapon);
        EXPECT_TRUE(samePoint(p.muzzle, q.muzzle));
        EXPECT_TRUE(p.spawn_tick == q.spawn_tick);
        EXPECT_TRUE(samePoint(p.end_position, q.end_position));
        EXPECT_TRUE(p.end_tick == q.end_tick);
        EXPECT_EQ(p.owner, q.owner);
        EXPECT_EQ(p.owner_team, q.owner_team);
    }
}

TEST(RemoteProjectileReconstructorGridTest, DiscsAtTheRoofAndADeployableMatchTheGridlessMap) {
    GameMap const map = loadMap("maps/katabatic_t2.map.ubd");
    ASSERT_TRUE(structureGridCovers(map.structure_grid, map.structures.size()));
    GameMap cleared = map;
    cleared.structure_grid = StructureGrid{};
    ASSERT_FALSE(structureGridCovers(cleared.structure_grid, cleared.structures.size()));
    ASSERT_NE(discWeapon(), weapon::WeaponType::k_none);

    std::optional<std::size_t> const roof = testing::highestPlainBox(map);
    ASSERT_TRUE(roof.has_value());
    StructurePrimitive const& b = map.structures[*roof];
    double const cx = b.center_x_mm;
    double const cy = b.center_y_mm;
    double const top = b.center_z_mm + b.half_z_mm;
    double const quarter = std::min(b.half_x_mm, b.half_y_mm) / 4.0;

    PlayerState const placer = makeAgent(cx, top, k_remote_id, suit::SuitType::k_medium);
    std::vector<DeployableState> deployables;
    DeployableState box;
    box.spawn.id = 1;
    box.spawn.kind = DeployableKind::k_box;
    box.live.center = pointMm(cx + quarter, cy, top + 500.0);
    box.spawn.half_extents =
        Vec3<ExactLength>{exactLengthFromMm(500), exactLengthFromMm(500), exactLengthFromMm(500)};
    box.live.hitpoints = 400;
    box.spawn.hitpoints_max = 400;
    deployables.push_back(box);
    deployables.push_back(placedDeployable(DeployableKind::k_mine, placer, 0,
                                           pointMm(cx - quarter, cy, top + 50.0), 2));

    TickPoint const start = tickFromNanos(0);
    std::vector<NetGameEvent> const events = {
        fireAt(start, 100, pointMm(cx - 3.0 * quarter, cy + 6000.0, top + 6000.0),
               pointMm(cx, cy, top)),
        fireAt(start, 101, pointMm(cx + 8000.0 + quarter, cy, top + 3000.0), box.live.center),
    };
    std::vector<PlayerState> const agents;

    RemoteProjectileReconstructor gridded(k_local_id);
    RemoteProjectileReconstructor plain(k_local_id);
    gridded.ingest(events, freeHeading());
    plain.ingest(events, freeHeading());
    bool any_ended = false;
    for (int t = 0; t < k_ticks; ++t) {
        TickPoint const now = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
        gridded.step(now, map, freeHeading(), deployables, agents);
        plain.step(now, cleared, freeHeading(), deployables, agents);
        expectSameOutputs(gridded, plain, t);
        any_ended = any_ended || !gridded.detonations().empty() || !gridded.bounces().empty();
    }
    // Both discs aim at solids within their reach, so the run exercises a structure contact.
    EXPECT_TRUE(any_ended);
}

}  // namespace
}  // namespace unbound
