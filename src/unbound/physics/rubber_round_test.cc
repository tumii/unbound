/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Rounds on a rubber patch: a bouncing round rebounds at full speed (slower off the patch), an
// impact round still bursts, a sticky round still sticks, a thrown flag falling fast bounces
// instead of landing and one falling slower than the minimum still lands. Rounds that bounce go
// through stepWorld (which forwards WorldState::rubber_patches); the flag through stepProjectile.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/rubber_patch.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

RubberPatch patchAt(double x_mm, double z_mm) {
    RubberPatch p;
    p.center = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), exactLengthFromMm(0),
                                      exactLengthFromMm(std::llround(z_mm))};
    p.source_weapon = WeaponType::k_grenade_impact_rubber;
    p.spawn_tick = tickFromNanos(0);
    return p;
}

double radiusMm() { return rubberPatchRadius(patchAt(0, 0)).numerical_value_in(mm); }

ProjectileState fallingRound(WeaponType w, std::int64_t z_mm, std::int64_t vz_mm_s,
                             TickPoint spawn) {
    ProjectileState p;
    p.spawn.weapon = w;
    p.spawn.id = 11;
    p.spawn.owner = 3;
    p.spawn.spawn_timestamp = spawn;
    p.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, z_mm * mm};
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{500 * mm / s, 0 * mm / s, vz_mm_s * mm / s};
    return p;
}

struct Tick {
    WorldState world;
    WorldStepEvents events;
};

// A world at tick 0 holding one round of `w` falling onto flatFloor() and, if given, a patch whose
// burst was 500 mm above the floor at `patch_x_mm`.
std::vector<Tick> run(WeaponType w, std::optional<double> patch_x_mm, int ticks,
                      std::int64_t z_mm = 3000, std::int64_t vz_mm_s = -15'000) {
    WorldState world;
    world.tick = tickFromNanos(0);
    world.projectiles.push_back(fallingRound(w, z_mm, vz_mm_s, world.tick));
    if (patch_x_mm) world.rubber_patches.push_back(patchAt(*patch_x_mm, 500.0));
    GameMap const map = flatFloor();
    std::vector<Tick> out;
    for (int i = 0; i < ticks; ++i) {
        Tick t;
        t.world = stepWorld(world, WorldInput{}, map, nullptr, &t.events);
        world = t.world;
        out.push_back(std::move(t));
        bool const thrown_left =
            std::any_of(world.projectiles.begin(), world.projectiles.end(),
                        [](ProjectileState const& p) { return p.spawn.id == 11; });
        if (!thrown_left) break;
    }
    return out;
}

Speed vz(ProjectileState const& p) { return Speed{p.live.velocity.z}; }
Speed gravityTick() { return k_gravity * k_physics_tick; }

// The index of the first tick whose round moves up after it moved down the tick before.
std::optional<std::size_t> firstRebound(std::vector<Tick> const& ticks) {
    for (std::size_t i = 1; i < ticks.size(); ++i) {
        if (ticks[i].world.projectiles.empty() || ticks[i - 1].world.projectiles.empty()) break;
        if (vz(ticks[i - 1].world.projectiles[0]) < 0.0 * m / s &&
            vz(ticks[i].world.projectiles[0]) > 0.0 * m / s) {
            return i;
        }
    }
    return std::nullopt;
}

TEST(RubberRoundTest, BouncyRoundInItsWindowReboundsAtFullSpeedOnAPatch) {
    std::vector<Tick> const on = run(WeaponType::k_grenade_bouncy_explosive, 0.0, 60);
    std::optional<std::size_t> const hit = firstRebound(on);
    ASSERT_TRUE(hit.has_value());
    Speed const impact = -vz(on[*hit - 1].world.projectiles[0]);
    EXPECT_GE(vz(on[*hit].world.projectiles[0]), impact - 2.0 * gravityTick());
}

TEST(RubberRoundTest, BouncyRoundOffThePatchReboundsSlower) {
    std::vector<Tick> const off =
        run(WeaponType::k_grenade_bouncy_explosive, 10.0 * radiusMm(), 60);
    std::optional<std::size_t> const hit = firstRebound(off);
    ASSERT_TRUE(hit.has_value());
    Speed const impact = -vz(off[*hit - 1].world.projectiles[0]);
    EXPECT_LT(vz(off[*hit].world.projectiles[0]), impact - 2.0 * gravityTick());
}

// The tick index at which the thrown round (id 11) has left the world, and the bursts up to it.
struct Burst {
    std::optional<std::size_t> gone_at;
    std::size_t bursts = 0;
};

Burst burstOf(std::vector<Tick> const& ticks) {
    Burst b;
    for (std::size_t i = 0; i < ticks.size(); ++i) {
        b.bursts += ticks[i].events.explosions.size();
        bool const present =
            std::any_of(ticks[i].world.projectiles.begin(), ticks[i].world.projectiles.end(),
                        [](ProjectileState const& p) { return p.spawn.id == 11; });
        if (!present) {
            b.gone_at = i;
            break;
        }
    }
    return b;
}

TEST(RubberRoundTest, ImpactRoundOnAPatchStillBurstsOnContact) {
    Burst const on = burstOf(run(WeaponType::k_grenade_impact_explosive, 0.0, 60));
    Burst const off = burstOf(run(WeaponType::k_grenade_impact_explosive, 10.0 * radiusMm(), 60));
    ASSERT_TRUE(off.gone_at.has_value());
    ASSERT_TRUE(on.gone_at.has_value());
    EXPECT_EQ(*on.gone_at, *off.gone_at);
    EXPECT_EQ(on.bursts, 1U);
}

TEST(RubberRoundTest, StickyRoundOnAPatchStillSticks) {
    std::vector<Tick> const on = run(WeaponType::k_grenade_sticky_explosive, 0.0, 60);
    bool stuck = false;
    for (Tick const& t : on) {
        for (ProjectileState const& p : t.world.projectiles) {
            if (p.live.motion == ProjectileMotion::k_stuck) stuck = true;
            EXPECT_LE(vz(p), 0.0 * m / s);
        }
    }
    EXPECT_TRUE(stuck);
}

// Steps one flag round with stepProjectile against `patches` until it stops being free or moves
// up, at most `ticks` ticks; the patch is active throughout.
ProjectileState stepFlag(std::int64_t z_mm, std::int64_t vz_mm_s,
                         std::vector<RubberPatch> const& patches, int ticks) {
    GameMap const map = flatFloor();
    TickPoint now = tickFromNanos(100'000'000);
    ProjectileState p = fallingRound(WeaponType::k_flag_throw, z_mm, vz_mm_s, now);
    for (int i = 0; i < ticks; ++i) {
        now = now + k_physics_tick_ns * ns;
        p = stepProjectile(p, map, now, freeHeading(), map.structures, patches);
        if (p.live.motion != ProjectileMotion::k_free || vz(p) > 0.0 * m / s) break;
    }
    return p;
}

TEST(RubberRoundTest, FlagFallingFastOntoAPatchBouncesInsteadOfLanding) {
    ProjectileState const p = stepFlag(3000, -15'000, {patchAt(0.0, 500.0)}, 60);
    EXPECT_EQ(p.live.motion, ProjectileMotion::k_free);
    EXPECT_GT(vz(p), 0.0 * m / s);
}

TEST(RubberRoundTest, FlagFallingFastOffAPatchLands) {
    ProjectileState const p = stepFlag(3000, -15'000, {}, 60);
    EXPECT_EQ(p.live.motion, ProjectileMotion::k_stuck);
}

TEST(RubberRoundTest, FlagTouchingDownSlowerThanTheMinimumLandsOnAPatch) {
    double const body_mm = weapon::describe(weapon::projectile(WeaponType::k_flag_throw))
                               .radius.numerical_value_in(mm);
    auto const vz_mm_s =
        static_cast<std::int64_t>(-0.3 * k_rubber_min_bounce_speed.numerical_value_in(mm / s));
    ProjectileState const p = stepFlag(static_cast<std::int64_t>(std::ceil(body_mm)) + 2, vz_mm_s,
                                       {patchAt(0.0, 500.0)}, 20);
    EXPECT_EQ(p.live.motion, ProjectileMotion::k_stuck);
}

// --- smoke: a rubber round bursts through stepWorld and its patch bounces an agent ---

PlayerState agentAt(std::uint64_t id, double x_mm, double z_mm, double vz_ms) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit::SuitType::k_medium;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), exactLengthFromMm(0),
                               exactLengthFromMm(std::llround(z_mm))};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.velocity =
        Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, std::llround(vz_ms * 1000.0) * mm / s};
    return p;
}

PlayerState const* agentById(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

TEST(RubberRoundSmokeTest, ImpactRubberRoundLeavesOnePatchThatBouncesAnAgentDroppedOnIt) {
    GameMap const map = flatFloor();
    WorldState world;
    world.tick = tickFromNanos(0);
    world.projectiles.push_back(
        fallingRound(WeaponType::k_grenade_impact_rubber, 1500, -10'000, world.tick));
    constexpr std::uint64_t k_bystander = 5;
    world.agents = {agentAt(k_bystander, 1000.0, 0.0, 0.0)};
    std::int32_t const armor = world.agents.front().live.vitals.armor;

    auto inputs = [](WorldState const& w) {
        WorldInput in;
        in.agent_inputs.assign(w.agents.size(), PlayerInputState{});
        return in;
    };

    // Step until the round's burst.
    std::optional<WorldStepEvents> burst_events;
    for (int i = 0; i < 100 && !burst_events; ++i) {
        WorldStepEvents ev;
        world = stepWorld(world, inputs(world), map, nullptr, &ev);
        if (!ev.explosions.empty()) burst_events = ev;
    }
    ASSERT_TRUE(burst_events.has_value());
    EXPECT_EQ(burst_events->explosions.size(), 1U);
    EXPECT_TRUE(burst_events->damage.empty());
    ASSERT_EQ(world.rubber_patches.size(), 1U);
    RubberPatch const patch = world.rubber_patches.front();
    EXPECT_EQ(patch.spawn_tick, world.tick);
    EXPECT_EQ(patch.source_weapon, WeaponType::k_grenade_impact_rubber);
    ASSERT_EQ(world.explosions.size(), 1U);
    EXPECT_EQ(patch.center.x, world.explosions.front().position.x);
    EXPECT_EQ(patch.center.y, world.explosions.front().position.y);
    EXPECT_EQ(patch.center.z, world.explosions.front().position.z);
    PlayerState const* bystander = agentById(world, k_bystander);
    ASSERT_NE(bystander, nullptr);
    EXPECT_EQ(bystander->live.vitals.armor, armor);
    EXPECT_EQ(bystander->live.body.velocity.x, 0 * mm / s);
    EXPECT_EQ(bystander->live.body.velocity.y, 0 * mm / s);

    // Drop a second agent onto the spot: it rebounds and loses nothing.
    constexpr std::uint64_t k_dropped = 6;
    // A hard landing, well below `surfaceLethalClosingSpeed`.
    double const fall_ms = -37.1;
    world.agents.push_back(
        agentAt(k_dropped, static_cast<double>(toMillimeters(patch.center.x)), 100.0, fall_ms));
    std::int32_t const dropped_armor = world.agents.back().live.vitals.armor;
    bool rebounded = false;
    for (int i = 0; i < 5; ++i) {
        world = stepWorld(world, inputs(world), map);
        PlayerState const* d = agentById(world, k_dropped);
        ASSERT_NE(d, nullptr);
        if (d->live.body.velocity.z > 0 * mm / s) {
            EXPECT_GE(Speed{d->live.body.velocity.z}, -fall_ms * m / s - 2.0 * gravityTick());
            rebounded = true;
            break;
        }
    }
    EXPECT_TRUE(rebounded);
    EXPECT_EQ(agentById(world, k_dropped)->live.vitals.armor, dropped_armor);

    // The patch has left the list at spawn + lifetime.
    while (world.tick - patch.spawn_tick < k_rubber_patch_lifetime_ns - k_physics_tick_ns * ns) {
        world = stepWorld(world, inputs(world), map);
        ASSERT_EQ(world.rubber_patches.size(), 1U);
    }
    world = stepWorld(world, inputs(world), map);
    EXPECT_EQ(world.tick - patch.spawn_tick, k_rubber_patch_lifetime_ns);
    EXPECT_TRUE(world.rubber_patches.empty());
}

}  // namespace
}  // namespace unbound
