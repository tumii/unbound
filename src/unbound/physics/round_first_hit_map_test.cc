/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Rounds against the solids of a baked map with pipes and regions: seeded random shockwave parts
// through stepProjectile, and the smoke of grenades thrown through stepWorld.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/structure_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;
using Rng = std::mt19937_64;
using weapon::WeaponType;

GameMap const& skatepark() {
    static GameMap const k_map = loadMap("maps/ubd_skatepark.map.ubd");
    return k_map;
}

double uniform(Rng& rng, double lo, double hi) {
    // Built from the raw bits: std::uniform_real_distribution differs between standard libraries.
    return lo + (hi - lo) * static_cast<double>(rng() >> 11U) * 0x1.0p-53;
}

Vec3Point<ExactLength> pointAt(V p) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(p.x)),
                                  exactLengthFromMm(std::llround(p.y)),
                                  exactLengthFromMm(std::llround(p.z))};
}

V posOf(Vec3Point<ExactLength> const& p) {
    return {static_cast<double>(toMillimeters(p.x)), static_cast<double>(toMillimeters(p.y)),
            static_cast<double>(toMillimeters(p.z))};
}

// How deep `p` lies in the solid: the push that would free it, 0 outside.
double depthIn(std::span<StructurePrimitive const> solid, V p) {
    if (!structureContainsPoint(solid.front(), p)) return 0.0;
    Vec3<Length> const at{p.x * mm, p.y * mm, p.z * mm};
    double depth = 0.0;
    for (SurfaceContact const& c : queryStructureContacts(solid, at, at, Length{})) {
        depth = std::max(depth, c.penetration.numerical_value_in(mm));
    }
    return depth;
}

// The longest stretch of the segment from `a` to `b` more than 2 mm deep in one solid, in mm, to a
// sample step. The 2 mm keep out a slide along a face, whose whole-mm positions lie on either side
// of it.
double longestInside(SolidSet const& solids, V a, V b) {
    constexpr double k_step_mm = 5.0;
    double const length = magnitude(b - a);
    int const steps = std::max(1, static_cast<int>(std::ceil(length / k_step_mm)));
    StructureBox const around{{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)},
                              {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}};
    double longest = 0.0;
    forEachSolidCandidate(solids, around, [&](std::size_t i) {
        int run = 0;
        for (int k = 0; k <= steps; ++k) {
            V const p = a + (b - a) * (static_cast<double>(k) / steps);
            run = depthIn(solids.single(i), p) > 2.0 ? run + 1 : 0;
            longest = std::max(longest, run * length / steps);
        }
    });
    return longest;
}

}  // namespace

TEST(RoundFirstHitMapTest, NoRandomShockwavePartsTickCrossesAStructure) {
    GameMap const& map = skatepark();
    ASSERT_FALSE(map.regions.empty());
    ASSERT_TRUE(std::any_of(map.structures.begin(), map.structures.end(),
                            [](auto const& s) { return s.kind == StructureKind::k_arc; }));
    SolidSet const solids{map};
    // A chord between two whole-mm positions on a curved face dips into it.
    constexpr double k_allowed_mm = 20.0;
    constexpr int k_shots = 2000;
    constexpr int k_ticks = 40;
    double const speed = launchSpeedMmPerSecond(WeaponType::k_boom_blaster);
    Rng rng(20);
    int shots = 0;
    int solid_bounces = 0;
    // The same flights if nothing stopped them, toward pipes and toward other solids: the measure
    // sees them cross.
    int unstopped_pipe = 0;
    int unstopped_other = 0;
    for (int n = 0; n < 20 * k_shots && shots < k_shots; ++n) {
        StructurePrimitive const& near = map.structures[rng() % map.structures.size()];
        V const start{std::round(near.center_x_mm + uniform(rng, -5000, 5000)),
                      std::round(near.center_y_mm + uniform(rng, -5000, 5000)),
                      std::round(near.center_z_mm + uniform(rng, -3000, 3000))};
        Vec3<Length> const pose{start.x * mm, start.y * mm, start.z * mm};
        // Toward the structure, off its centre by up to 1.5 m.
        V const raw = V{near.center_x_mm + uniform(rng, -1500, 1500),
                        near.center_y_mm + uniform(rng, -1500, 1500),
                        near.center_z_mm + uniform(rng, -1500, 1500)} -
                      start;
        if (magnitude(raw) < 100.0 ||
            !queryStructureContacts(solids, pose, pose, 1.0 * mm).empty() ||
            insideSolid(map, start.x * mm, start.y * mm, start.z * mm, 0.0 * mm)) {
            continue;
        }
        ++shots;
        if (longestInside(solids, start, start + raw * (20'000.0 / magnitude(raw))) >
            k_allowed_mm) {
            ++(near.kind == StructureKind::k_arc ? unstopped_pipe : unstopped_other);
        }
        V const v = raw * (speed / magnitude(raw));
        ProjectileState p;
        p.spawn.id = 1;
        p.spawn.owner = 99;
        p.spawn.weapon = WeaponType::k_boom_blaster;
        p.live.position = pointAt(start);
        p.live.prev_position = p.live.position;
        p.live.velocity =
            Vec3<ExactSpeed>{std::llround(v.x) * (mm / s), std::llround(v.y) * (mm / s),
                             std::llround(v.z) * (mm / s)};
        for (int t = 1; t <= k_ticks && !p.live.left_map_at; ++t) {
            ProjectileState const next =
                stepProjectile(p, map, tickFromNanos(t * k_physics_tick_ns));
            if (next.scratch.impact_solid >= 0) ++solid_bounces;
            V const a = posOf(p.live.position);
            V const b = posOf(next.live.position);
            ASSERT_LE(longestInside(solids, a, b), k_allowed_mm)
                << "shot " << n << " tick " << t << ": (" << a.x << ", " << a.y << ", " << a.z
                << ") to (" << b.x << ", " << b.y << ", " << b.z << "), velocity "
                << p.live.velocity.x << ", " << p.live.velocity.y << ", " << p.live.velocity.z;
            p = next;
        }
    }
    EXPECT_EQ(shots, k_shots);
    EXPECT_GT(solid_bounces, k_shots / 4) << "setup: the parts meet structures";
    EXPECT_GT(unstopped_pipe, 0);
    EXPECT_GT(unstopped_other, k_shots / 4);
}

// Smoke: a medium suit on the skatepark's highest flat box throws a bouncy grenade each way; every
// grenade stays out of the solids until it bursts, and grenades bounce on the way.
TEST(RoundFirstHitMapSmokeTest, AThrownGrenadeBouncesOutsideTheSolidsUntilItBursts) {
    GameMap const& map = skatepark();
    SolidSet const solids{map};
    std::optional<std::size_t> const roof = testing::highestPlainBox(map);
    ASSERT_TRUE(roof.has_value());
    StructurePrimitive const& host = map.structures[*roof];
    V const feet{host.center_x_mm, host.center_y_mm, host.center_z_mm + host.half_z_mm};
    WeaponType const grenade = WeaponType::k_grenade_bouncy_explosive;
    double const radius =
        weapon::describe(weapon::projectile(grenade)).radius.numerical_value_in(mm);
    // The map can press a grenade a few mm into a pipe's side; its centre stays far outside.
    Length const probe = radius / 2.0 * mm;
    int bounces = 0;
    for (V const dir : {V{1, 0, 0}, V{-1, 0, 0}, V{0, 1, 0}, V{0, -1, 0}}) {
        SCOPED_TRACE(::testing::Message() << "thrown along " << dir.x << ", " << dir.y);
        PlayerState thrower;
        thrower.spawn.agent_id = 9;
        thrower.spawn.suit_type = suit::SuitType::k_medium;
        thrower.spawn.arm_weapon = grenade;
        thrower.live.vitals.energy = suit::describe(suit::SuitType::k_medium).energy;
        thrower.live.vitals.armor = suit::describe(suit::SuitType::k_medium).armor;
        thrower.live.arm.item = armItemForWeapon(grenade);
        thrower.live.arm.items_ready = 1;
        thrower.live.body.position = pointAt(feet);
        thrower.live.body.prev_position = thrower.live.body.position;
        thrower.live.body.grounded = true;
        WorldState world;
        world.rules.constraint = freeHeading();
        world.agents.push_back(thrower);

        std::optional<std::uint64_t> round;
        bool burst = false;
        for (int t = 0; t < 1500 && !burst; ++t) {
            PlayerInputState in;
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            in.controls.aim_target = pointAt(feet + dir * 20'000.0);
            in.intents.throw_held = t < 20;
            WorldInput input;
            input.agent_inputs.push_back(AgentInput(in));
            WorldStepEvents events;
            world = stepWorld(world, input, map, nullptr, &events);
            if (!round && !events.fires.empty()) round = events.fires.front().projectile_id;
            if (!round) continue;
            for (ExplosionEvent const& e : events.explosions) {
                burst = burst || e.projectile_id == *round;
            }
            for (ProjectileState const& p : world.projectiles) {
                if (p.spawn.id != *round) continue;
                if (p.scratch.bounced_this_tick) ++bounces;
                Vec3<Length> const c{p.live.position.x, p.live.position.y, p.live.position.z};
                EXPECT_TRUE(queryStructureContacts(solids, c, c, probe).empty())
                    << "in a structure at tick " << t;
                EXPECT_FALSE(insideSolid(map, c.x, c.y, c.z, k_ground_epsilon_mm * mm))
                    << "in the ground at tick " << t;
            }
        }
        ASSERT_TRUE(round.has_value()) << "setup: never threw";
        EXPECT_TRUE(burst);
    }
    EXPECT_GT(bounces, 0);
}

}  // namespace unbound
