/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenarios through stepWorld as the app runs it: a light fires the thumper at a wall 10 m
// away, a heavy fires grenade launcher L, a light fires the ball launcher. Each run is repeated to
// check that the same inputs give the same events.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 7;
// verticalSideCavern's wall stands at x = +8000 mm with a 200 mm half-width: its face is at
// x = 7800 mm, so a shooter at x = -2200 mm stands 10 m from it.
constexpr std::int64_t k_wall_face_mm = 7'800;
constexpr std::int64_t k_shooter_x_mm = k_wall_face_mm - 10'000;

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

// A grounded `suit` at (k_shooter_x_mm, 0, 0) holding `gun` in the first numbered slot it fits.
PlayerState shooterWith(suit::SuitType suit, WeaponType gun) {
    PlayerState a;
    a.spawn.agent_id = k_shooter;
    a.spawn.team_id = 1;
    a.spawn.suit_type = suit;
    a.live.vitals.energy = suit::describe(suit).energy;
    a.live.vitals.armor = suit::describe(suit).armor;
    a.live.body.grounded = true;
    a.live.body.position = Vec3Point<ExactLength>{k_shooter_x_mm * mm, 0 * mm, 0 * mm};
    a.live.body.prev_position = a.live.body.position;
    a.live.arm.items_ready = armCapacity(suit, a.live.arm.item);
    for (std::size_t i = 1; i <= 4; ++i) a.spawn.loadout.weapons[i] = WeaponType::k_none;
    for (std::size_t i = 1; i <= 4; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        Loadout const probe{.suit = suit, .weapons = a.spawn.loadout.weapons};
        if (!weaponFitsLoadout(probe, slot, gun)) continue;
        a.spawn.loadout.weapons[i] = gun;
        a.live.slots.magazine_rounds[i] = magazineRounds(gun);
        a.live.slots.current = static_cast<std::uint8_t>(i);
        return a;
    }
    ADD_FAILURE() << "no numbered slot of suit " << static_cast<int>(suit) << " fits "
                  << weapon::name(gun);
    return a;
}

struct ShotRun {
    std::vector<FireEvent> fires;
    std::vector<BounceEvent> bounces;
    std::vector<ExplosionEvent> explosions;
    std::vector<DespawnEvent> despawns;
    // Per shot: the muzzle of the post-step shooter for that shot's spawn count.
    std::vector<Vec3<Length>> muzzles;
    WorldState last;
};

// Steps `ticks` ticks; the shooter presses the trigger on the first tick only, aiming at the wall
// face at eye height.
ShotRun run(PlayerState const& shooter, GameMap const& map, int ticks) {
    WorldState world;
    world.agents.push_back(shooter);
    Vec3<Length> const eye = eyePoint(shooter);
    Vec3Point<ExactLength> const aim{k_wall_face_mm * mm, 0 * mm,
                                     std::llround(eye.z.numerical_value_in(mm)) * mm};
    ShotRun r;
    for (int t = 0; t < ticks; ++t) {
        PlayerInputState in;
        in.controls.aim_target = aim;
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        in.controls.fire_held = t == 0;
        in.intents.fire_pressed = t == 0;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        world = stepWorld(world, wi, map, nullptr, &events);
        PlayerState const* author = findAgent(world, k_shooter);
        for (AgentActionRecord const& a : events.actions) {
            if (a.agent_id != k_shooter || a.action.kind != ActionKind::k_fire) continue;
            if (author == nullptr) continue;
            std::uint64_t const count = a.action.first_projectile_id & 0xFFFF'FFFFU;
            r.muzzles.push_back(muzzlePoint(*author, weaponAimOf(*author), count));
        }
        r.fires.insert(r.fires.end(), events.fires.begin(), events.fires.end());
        r.bounces.insert(r.bounces.end(), events.bounces.begin(), events.bounces.end());
        r.explosions.insert(r.explosions.end(), events.explosions.begin(), events.explosions.end());
        r.despawns.insert(r.despawns.end(), events.despawns.begin(), events.despawns.end());
    }
    r.last = world;
    return r;
}

int ticksFor(NanosecondI64 span) {
    return static_cast<int>(span.numerical_value_in(ns) / k_physics_tick_ns) + 20;
}

Vec3<Length> asLength(Vec3Point<ExactLength> const& p) { return Vec3<Length>{p.x, p.y, p.z}; }

template <typename V>
bool same(V const& a, V const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

void expectSameEvents(ShotRun const& a, ShotRun const& b) {
    ASSERT_EQ(a.fires.size(), b.fires.size());
    for (std::size_t i = 0; i < a.fires.size(); ++i) {
        EXPECT_EQ(a.fires[i].projectile_id, b.fires[i].projectile_id);
        EXPECT_TRUE(same(a.fires[i].position, b.fires[i].position));
        EXPECT_TRUE(same(a.fires[i].velocity, b.fires[i].velocity));
    }
    ASSERT_EQ(a.bounces.size(), b.bounces.size());
    for (std::size_t i = 0; i < a.bounces.size(); ++i) {
        EXPECT_EQ(a.bounces[i].tick, b.bounces[i].tick);
        EXPECT_TRUE(same(a.bounces[i].position, b.bounces[i].position));
        EXPECT_TRUE(same(a.bounces[i].velocity, b.bounces[i].velocity));
    }
    ASSERT_EQ(a.explosions.size(), b.explosions.size());
    for (std::size_t i = 0; i < a.explosions.size(); ++i) {
        EXPECT_EQ(a.explosions[i].tick, b.explosions[i].tick);
        EXPECT_TRUE(same(a.explosions[i].position, b.explosions[i].position));
    }
    ASSERT_EQ(a.last.projectiles.size(), b.last.projectiles.size());
    for (std::size_t i = 0; i < a.last.projectiles.size(); ++i) {
        EXPECT_TRUE(same(a.last.projectiles[i].live.position, b.last.projectiles[i].live.position));
    }
}

// A fired launcher shell: one shot of the shell, every bounce before its blast, and one blast of
// the weapon inside the cavern by the weapon's hard fuse.
void expectShellFliesAndExplodes(ShotRun const& r, WeaponType gun) {
    ASSERT_EQ(r.fires.size(), 1U);
    EXPECT_EQ(r.fires[0].weapon, gun);
    EXPECT_EQ(weapon::projectile(r.fires[0].weapon), weapon::ProjectileType::k_launcher_grenade);
    EXPECT_GT(r.fires[0].velocity.x, 0 * mm / s);

    std::vector<ExplosionEvent> blasts;
    for (ExplosionEvent const& e : r.explosions) {
        if (e.projectile_id == r.fires[0].projectile_id) blasts.push_back(e);
    }
    ASSERT_EQ(blasts.size(), 1U);
    EXPECT_EQ(blasts[0].weapon, gun);
    EXPECT_GT(blasts[0].position.x, r.fires[0].position.x);
    EXPECT_LE(blasts[0].position.x, k_wall_face_mm * mm);
    weapon::Fuse const* fuse = extension<weapon::Fuse>(gun);
    ASSERT_NE(fuse, nullptr);
    EXPECT_LE(blasts[0].tick - r.fires[0].tick, fuse->hard_fuse + k_physics_tick_ns * ns);
    for (BounceEvent const& b : r.bounces) {
        if (b.projectile_id != r.fires[0].projectile_id) continue;
        EXPECT_LE(b.tick, blasts[0].tick);
    }
    for (ProjectileState const& p : r.last.projectiles) {
        EXPECT_NE(p.spawn.id, r.fires[0].projectile_id) << "the shell outlived its blast";
    }
}

}  // namespace

TEST(LauncherShellSmokeTest, LightThumperShellFliesAtTheWallAndExplodes) {
    WeaponType const gun = WeaponType::k_thumper;
    PlayerState const light = shooterWith(suit::SuitType::k_light, gun);
    GameMap const map = verticalSideCavern();
    ShotRun const r = run(light, map, ticksFor(extension<weapon::Fuse>(gun)->hard_fuse));
    expectShellFliesAndExplodes(r, gun);

    // k_impact: triggers on its first contact, never bounces -- here the wall face.
    ASSERT_EQ(weapon::describe(gun).behavior, weapon::ImpactBehavior::k_impact);
    ASSERT_EQ(r.fires.size(), 1U);
    for (BounceEvent const& b : r.bounces) EXPECT_NE(b.projectile_id, r.fires[0].projectile_id);
    Length const radius = weapon::describe(weapon::ProjectileType::k_launcher_grenade).radius;
    for (ExplosionEvent const& e : r.explosions) {
        if (e.projectile_id != r.fires[0].projectile_id) continue;
        Length const gap = Length{k_wall_face_mm * mm} - Length{e.position.x};
        EXPECT_QUANTITY_NEAR(gap, 0.0 * mm, radius + 1.0 * mm);
    }
}

TEST(LauncherShellSmokeTest, HeavyGrenadeLauncherLShellFliesAndExplodes) {
    WeaponType const gun = WeaponType::k_grenade_launcher_l;
    PlayerState const heavy = shooterWith(suit::SuitType::k_heavy, gun);
    GameMap const map = verticalSideCavern();
    ShotRun const r = run(heavy, map, ticksFor(extension<weapon::Fuse>(gun)->hard_fuse));
    expectShellFliesAndExplodes(r, gun);
}

TEST(LauncherShellSmokeTest, LightBallLauncherBallSpawnsAtTheMuzzle) {
    WeaponType const gun = WeaponType::k_ball_launcher;
    PlayerState const light = shooterWith(suit::SuitType::k_light, gun);
    GameMap const map = verticalSideCavern();
    ShotRun const r = run(light, map, 30);
    ASSERT_EQ(r.fires.size(), 1U);
    ASSERT_EQ(r.muzzles.size(), 1U);
    EXPECT_EQ(weapon::projectile(r.fires[0].weapon), weapon::ProjectileType::k_ball);
    Vec3<Length> const origin = asLength(r.fires[0].position);
    EXPECT_QUANTITY_NEAR(r.muzzles[0].x, origin.x, 1.0 * mm);
    EXPECT_QUANTITY_NEAR(r.muzzles[0].y, origin.y, 1.0 * mm);
    EXPECT_QUANTITY_NEAR(r.muzzles[0].z, origin.z, 1.0 * mm);
    EXPECT_GT(r.fires[0].velocity.x, 0 * mm / s);
}

TEST(LauncherShellSmokeTest, EachScenarioGivesTheSameEventsOnTwoRuns) {
    GameMap const map = verticalSideCavern();
    struct Case {
        suit::SuitType suit;
        WeaponType gun;
        int ticks;
    };
    for (Case const& c : {Case{suit::SuitType::k_light, WeaponType::k_thumper, 200},
                          Case{suit::SuitType::k_heavy, WeaponType::k_grenade_launcher_l, 200},
                          Case{suit::SuitType::k_light, WeaponType::k_ball_launcher, 100}}) {
        SCOPED_TRACE(weapon::name(c.gun));
        PlayerState const shooter = shooterWith(c.suit, c.gun);
        expectSameEvents(run(shooter, map, c.ticks), run(shooter, map, c.ticks));
    }
}

}  // namespace unbound
