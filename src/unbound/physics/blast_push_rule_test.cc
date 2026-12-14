/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The agent blast push rule against its headers: the process-wide setting, agentBlastDistanceMm
// (capsule surface distance) for every suit, and applyExplosionForce's agent pass under
// k_tribes2. Relations only: no radius, impulse, mass or speed literal is pinned. Every test that
// sets the rule restores k_feet in TearDown, since the rule is process-wide.
#include "src/unbound/physics/blast_push_rule.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/explosion_cover.hpp"
#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_all_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr weapon::WeaponType k_explosive = weapon::WeaponType::k_disc_launcher_m;

class BlastPushRuleTest : public ::testing::Test {
   protected:
    void TearDown() override { setBlastPushRule(BlastPushRule::k_feet); }
};

Vec3Point<ExactLength> pointAt(double x, double y, double z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)),
                                  exactLengthFromMm(std::llround(y)),
                                  exactLengthFromMm(std::llround(z))};
}

double radiusOf(suit::SuitType s) { return toMillimetersF64(suitCapsule(s).radius_mm); }
double heightOf(suit::SuitType s) { return toMillimetersF64(suitCapsule(s).heightMm()); }

double length(V const& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

// --- the setting ------------------------------------------------------------------------------

TEST_F(BlastPushRuleTest, DefaultsToFeetAndReadsBackTheLastValueSet) {
    EXPECT_EQ(blastPushRule(), BlastPushRule::k_feet);
    setBlastPushRule(BlastPushRule::k_tribes2);
    EXPECT_EQ(blastPushRule(), BlastPushRule::k_tribes2);
    setBlastPushRule(BlastPushRule::k_feet);
    EXPECT_EQ(blastPushRule(), BlastPushRule::k_feet);
}

// --- agentBlastDistanceMm ---------------------------------------------------------------------

constexpr double k_fx = 1234.0;
constexpr double k_fy = -567.0;
constexpr double k_fz = 89.0;

PlayerState standing(suit::SuitType s, double x = k_fx, double y = k_fy, double z = k_fz) {
    PlayerState a;
    a.spawn.suit_type = s;
    a.live.body.position = pointAt(x, y, z);
    return a;
}

TEST(AgentBlastDistanceTest, IsZeroAtTheCapsuleCentreAndOnItsSurface) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        double const r = radiusOf(s);
        double const h = heightOf(s);
        EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy, k_fz + h / 2}), 0.0, 1e-6);
        EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx + r, k_fy, k_fz + h / 2}), 0.0, 1e-6);
        EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy - r, k_fz + h / 2}), 0.0, 1e-6);
        EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy, k_fz}), 0.0, 1e-6) << "feet";
        EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy, k_fz + h}), 0.0, 1e-6) << "head";
    }
}

TEST(AgentBlastDistanceTest, BesideTheBodyIsHorizontalDistanceMinusRadius) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        double const r = radiusOf(s);
        double const h = heightOf(s);
        for (double const x : {r + 1.0, r + 700.0, 3.0 * r + 2500.0}) {
            EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx + x, k_fy, k_fz + h / 2}), x - r, 1e-6);
            // Anywhere between the axis ends counts the same.
            EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy - x, k_fz + r}), x - r, 1e-6);
            EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy + x, k_fz + h - r}), x - r, 1e-6);
        }
    }
}

TEST(AgentBlastDistanceTest, StraightBelowTheFeetIsTheDepth) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        for (double const d : {2.0, 400.0, 3000.0}) {
            EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy, k_fz - d}), d, 1e-6);
        }
    }
}

TEST(AgentBlastDistanceTest, AboveTheTopAxisEndIsHeightOverItMinusRadius) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        double const r = radiusOf(s);
        double const top = k_fz + heightOf(s) - r;
        for (double const e : {r + 1.0, r + 500.0, 4.0 * r}) {
            EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy, top + e}), e - r, 1e-6);
        }
    }
}

TEST(AgentBlastDistanceTest, NeverExceedsTheDistanceToTheFeet) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        for (double dx = -4000.0; dx <= 4000.0; dx += 650.0) {
            for (double dy = -3000.0; dy <= 3000.0; dy += 1100.0) {
                for (double dz = -2500.0; dz <= 4500.0; dz += 450.0) {
                    double const d = agentBlastDistanceMm(a, V{k_fx + dx, k_fy + dy, k_fz + dz});
                    EXPECT_GE(d, 0.0);
                    EXPECT_LE(d, length(V{dx, dy, dz}) + 1e-9) << dx << " " << dy << " " << dz;
                }
            }
        }
    }
}

TEST(AgentBlastDistanceTest, IsTranslationInvariant) {
    V const shift{5000.0, -3000.0, 700.0};
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        PlayerState const moved = standing(s, k_fx + shift.x, k_fy + shift.y, k_fz + shift.z);
        for (V const c : {V{k_fx + 900, k_fy, k_fz + 300}, V{k_fx - 200, k_fy + 2500, k_fz - 800},
                          V{k_fx, k_fy, k_fz + 4000}, V{k_fx + 100, k_fy + 50, k_fz + 600}}) {
            V const c2{c.x + shift.x, c.y + shift.y, c.z + shift.z};
            EXPECT_NEAR(agentBlastDistanceMm(a, c), agentBlastDistanceMm(moved, c2), 1e-9);
        }
    }
}

// --- applyExplosionForce under k_tribes2 ------------------------------------------------------

Explosion blastAt(V const& p) {
    Explosion e;
    e.position = pointAt(p.x, p.y, p.z);
    e.source_weapon = k_explosive;
    e.spawn_timestamp = tickFromNanos(1'000'000'000);
    return e;
}

double blastRadiusMm() { return toMillimetersF64(explosionRadius(blastAt(V{0, 0, 0}))); }

PlayerState target(suit::SuitType s) {
    PlayerState a;
    a.spawn.agent_id = 7;
    a.spawn.suit_type = s;
    a.live.vitals.armor = suit::describe(s).armor;
    a.live.vitals.shield = k_shield_max_hitpoints;
    a.live.body.position = pointAt(0, 0, 0);
    return a;
}

struct Outcome {
    V velocity;
    std::int32_t hitpoints = 0;
    std::size_t damage_events = 0;
};

std::int32_t hitpointsOf(PlayerState const& p) {
    return p.live.vitals.shield + p.live.vitals.armor;
}

Outcome blast(BlastPushRule rule, PlayerState const& agent, V const& centre,
              GameMap const* cover = nullptr) {
    setBlastPushRule(rule);
    auto const yield = yieldPropertiesForWeapon(k_explosive);
    std::vector<PlayerState> agents = {agent};
    std::vector<ProjectileState> projectiles;
    std::vector<DamageEvent> damage;
    std::vector<DeployableState> deployables;
    std::vector<DeployableDamageEvent> deployable_damage;
    std::vector<BucklerBlockEvent> blocks;
    applyExplosionForce(blastAt(centre), yield.explosion_peak_impulse, yield.explosion_blast_yield,
                        /*source_owner=*/0, /*source_team=*/0, &agents, &projectiles, &damage,
                        /*friendly_fire=*/false, &deployables, &deployable_damage, &blocks, cover);
    Vec3<ExactSpeed> const& v = agents[0].live.body.velocity;
    Outcome out;
    out.velocity = V{static_cast<double>(v.x.numerical_value_in(mm / s)),
                     static_cast<double>(v.y.numerical_value_in(mm / s)),
                     static_cast<double>(v.z.numerical_value_in(mm / s))};
    out.hitpoints = hitpointsOf(agents[0]);
    out.damage_events = damage.size();
    return out;
}

TEST_F(BlastPushRuleTest, Tribes2BurstJustBelowTheFeetGivesTheFullPushStraightUp) {
    ASSERT_DOUBLE_EQ(explosionFalloffAt(blastRadiusMm() * mm, 2.0 * mm), 1.0)
        << "setup: 2 mm lies inside the full-falloff distance";
    for (suit::SuitType const s : k_all_suits) {
        Outcome const t2 = blast(BlastPushRule::k_tribes2, target(s), V{0, 0, -2});
        Outcome const feet = blast(BlastPushRule::k_feet, target(s), V{0, 0, -2});
        EXPECT_EQ(t2.velocity.x, 0.0);
        EXPECT_EQ(t2.velocity.y, 0.0);
        EXPECT_GT(t2.velocity.z, 0.0);
        // Both rules have f = 1 here, so both give the full peak_impulse / mass.
        EXPECT_EQ(t2.velocity.z, feet.velocity.z) << static_cast<int>(s);
    }
}

TEST_F(BlastPushRuleTest, Tribes2BurstLevelWithTheCapsuleCentrePushesHorizontally) {
    for (suit::SuitType const s : k_all_suits) {
        double const x = radiusOf(s) + 0.25 * blastRadiusMm();
        Outcome const t2 = blast(BlastPushRule::k_tribes2, target(s), V{-x, 0, heightOf(s) / 2});
        EXPECT_GT(t2.velocity.x, 0.0) << static_cast<int>(s);
        EXPECT_EQ(t2.velocity.z, 0.0) << static_cast<int>(s);
    }
}

TEST_F(BlastPushRuleTest, Tribes2BurstAboveTheCapsuleCentrePushesDown) {
    for (suit::SuitType const s : k_all_suits) {
        double const x = radiusOf(s) + 0.25 * blastRadiusMm();
        Outcome const t2 =
            blast(BlastPushRule::k_tribes2, target(s), V{-x, 0, heightOf(s) / 2 + 300.0});
        EXPECT_GT(t2.velocity.x, 0.0) << static_cast<int>(s);
        EXPECT_LT(t2.velocity.z, 0.0) << static_cast<int>(s);
    }
}

TEST_F(BlastPushRuleTest, Tribes2HeadHeightBurstAtMidRangePushesHarderThanFeet) {
    double const big_r = blastRadiusMm();
    for (suit::SuitType const s : k_all_suits) {
        double const r = radiusOf(s);
        ASSERT_LT(big_r / 2 + r, big_r) << "setup: the band (R/2 + r, R) is not empty";
        double const x = 0.5 * ((big_r / 2 + r) + big_r);
        V const centre{-x, 0, heightOf(s)};
        Outcome const t2 = blast(BlastPushRule::k_tribes2, target(s), centre);
        Outcome const feet = blast(BlastPushRule::k_feet, target(s), centre);
        EXPECT_GT(length(t2.velocity), length(feet.velocity)) << static_cast<int>(s);
    }
}

TEST_F(BlastPushRuleTest, Tribes2BurstInsideTheCapsuleDealsTheSameDamageAsOneAtTheFeet) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = target(s);
        Outcome const inside =
            blast(BlastPushRule::k_tribes2, a, V{0.3 * radiusOf(s), 0, heightOf(s) / 2});
        Outcome const at_feet = blast(BlastPushRule::k_tribes2, a, V{0, 0, 0});
        EXPECT_LT(at_feet.hitpoints, hitpointsOf(a)) << "setup: the burst hurts";
        EXPECT_EQ(inside.hitpoints, at_feet.hitpoints) << static_cast<int>(s);
    }
}

TEST_F(BlastPushRuleTest, Tribes2BurstBesideBeyondRadiusPlusCapsuleRadiusDoesNothing) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = target(s);
        double const x = blastRadiusMm() + radiusOf(s) + 200.0;
        Outcome const t2 = blast(BlastPushRule::k_tribes2, a, V{-x, 0, heightOf(s) / 2});
        EXPECT_EQ(length(t2.velocity), 0.0) << static_cast<int>(s);
        EXPECT_EQ(t2.hitpoints, hitpointsOf(a)) << static_cast<int>(s);
        EXPECT_EQ(t2.damage_events, 0u) << static_cast<int>(s);
    }
}

TEST_F(BlastPushRuleTest, Tribes2PushIsNeverWeakerThanFeetOverASweep) {
    double const big_r = blastRadiusMm();
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = target(s);
        double const h = heightOf(s);
        for (double fx = -1.1; fx <= 1.1; fx += 0.2) {
            for (double fz = -0.5; fz <= 1.5; fz += 0.25) {
                V const centre{fx * big_r, 0.3 * fx * big_r, fz * h};
                Outcome const t2 = blast(BlastPushRule::k_tribes2, a, centre);
                Outcome const feet = blast(BlastPushRule::k_feet, a, centre);
                // Per-component rounding to whole mm/s bounds the magnitude difference.
                EXPECT_GE(length(t2.velocity), length(feet.velocity) - 1.0)
                    << static_cast<int>(s) << " at " << centre.x << " " << centre.z;
            }
        }
    }
}

StructurePrimitive wallBox(double cx, double half_x, double half_y, double z0, double z1) {
    StructurePrimitive w;
    w.kind = StructureKind::k_box;
    w.center_x_mm = cx;
    w.center_z_mm = 0.5 * (z0 + z1);
    w.half_x_mm = half_x;
    w.half_y_mm = half_y;
    w.half_z_mm = 0.5 * (z1 - z0);
    return w;
}

TEST_F(BlastPushRuleTest, Tribes2FullyCoveredAgentIsNeitherPushedNorHurt) {
    GameMap const open = flatGroundMap();
    GameMap walled = flatGroundMap();
    // Burst at x = 0, agent beside it at x = 3000, a wall wider and taller than any suit between.
    walled.structures = {wallBox(-1500, 100, 3000, 0, 4000)};
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = target(s);
        V const centre{-3000.0, 0, 300.0};
        Outcome const in_open = blast(BlastPushRule::k_tribes2, a, centre, &open);
        ASSERT_GT(length(in_open.velocity), 0.0) << "setup: the open burst reaches the agent";
        Outcome const covered = blast(BlastPushRule::k_tribes2, a, centre, &walled);
        EXPECT_EQ(length(covered.velocity), 0.0) << static_cast<int>(s);
        EXPECT_EQ(covered.hitpoints, hitpointsOf(a)) << static_cast<int>(s);
    }
}

}  // namespace
}  // namespace unbound
