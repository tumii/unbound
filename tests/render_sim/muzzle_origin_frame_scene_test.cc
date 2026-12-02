/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke, end to end: a medium suit strafing at 30 m/s fires its small-carrier gun and throws its
// arm grenade through stepWorld; the produced agent drawn as the ego by buildFrameScene at the
// tick's start (agent_frac 0, pose_frac 0) holds the drawn muzzle and throw origin on the new
// round's prev_position and on its FireEvent.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/shell/frame_scene.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 4;
constexpr suit::SuitType k_suit = suit::SuitType::k_medium;
constexpr std::uint16_t k_yaw = 9000;  // off the axes

Vec3<Length> asLength(Vec3Point<ExactLength> const& p) { return Vec3<Length>{p.x, p.y, p.z}; }

GameMap wideFloor() {
    constexpr std::uint32_t k_n = 101;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

// A medium 20 m up, view level at k_yaw, sliding to its right at 30 m/s.
PlayerState strafingMedium() {
    PlayerState p;
    p.spawn.agent_id = k_shooter;
    p.spawn.suit_type = k_suit;
    p.live.vitals.energy = suit::describe(k_suit).energy;
    p.live.vitals.armor = suit::describe(k_suit).armor;
    p.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 20'000 * mm};
    p.live.body.prev_position = p.live.body.position;
    p.live.look.view_yaw = k_yaw;
    double const yaw = yawFromQuantum(k_yaw);
    p.live.body.velocity =
        Vec3<ExactSpeed>{std::llround(30'000.0 * std::sin(yaw)) * (mm / s),
                         std::llround(-30'000.0 * std::cos(yaw)) * (mm / s), 0 * (mm / s)};
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        p.spawn.loadout.weapons[static_cast<std::size_t>(s)] = WeaponType::k_none;
    }
    return p;
}

PlayerInputState jettingRight(PlayerState const& p) {
    PlayerInputState in;
    in.controls.view_yaw = k_yaw;
    in.controls.jet_held = true;
    in.controls.move_right = true;
    Vec3<Length> const aim = eyePoint(p) + aimDirFromViewAngles(p) * (50'000.0 * mm);
    in.controls.aim_target =
        Vec3Point<ExactLength>{std::llround(aim.x.numerical_value_in(mm)) * mm,
                               std::llround(aim.y.numerical_value_in(mm)) * mm,
                               std::llround(aim.z.numerical_value_in(mm)) * mm};
    return in;
}

struct Launch {
    PlayerState author;
    ProjectileState round;
    FireEvent fire;
};

// Steps until the shooter performs `kind`; the stepped author, the action's first round and its
// FireEvent.
template <typename Script>
std::optional<Launch> launchOf(PlayerState const& shooter, GameMap const& map, ActionKind kind,
                               Script script) {
    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(shooter);
    for (int t = 0; t < 200; ++t) {
        PlayerInputState in = script(t, world.agents.at(0));
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        WorldState const next = stepWorld(world, wi, map, nullptr, &events);
        for (AgentActionRecord const& r : events.actions) {
            if (r.agent_id != k_shooter || r.action.kind != kind) continue;
            Launch out;
            out.author = next.agents.at(0);
            bool round = false;
            bool fire = false;
            for (ProjectileState const& p : next.projectiles) {
                if (p.spawn.id == r.action.first_projectile_id) {
                    out.round = p;
                    round = true;
                }
            }
            for (FireEvent const& f : events.fires) {
                if (f.projectile_id == r.action.first_projectile_id) {
                    out.fire = f;
                    fire = true;
                }
            }
            if (!round || !fire) return std::nullopt;
            return out;
        }
        world = next;
    }
    return std::nullopt;
}

// The scene the app builds with the stepped author as the ego, drawn at the tick's start.
PlayerState drawnEgo(PlayerState const& author) {
    app::FrameSceneInput in;
    in.ego_has_body = true;
    in.ego = author;
    in.agent_frac = 0.0;
    in.pose_frac = 0.0;
    return app::buildFrameScene(in, ColorPalette{}).ego;
}

void expectWithinAMillimetre(Vec3<Length> const& drawn, Vec3Point<ExactLength> const& at) {
    EXPECT_QUANTITY_NEAR(drawn.x, asLength(at).x, 1.0 * mm);
    EXPECT_QUANTITY_NEAR(drawn.y, asLength(at).y, 1.0 * mm);
    EXPECT_QUANTITY_NEAR(drawn.z, asLength(at).z, 1.0 * mm);
}

Length moved(PlayerState const& a) {
    return magnitude(asLength(a.live.body.position) - asLength(a.live.body.prev_position));
}

TEST(MuzzleOriginFrameSceneSmokeTest, AStrafingMediumsRoundLeavesTheMuzzleDrawnAtTheTicksStart) {
    GameMap const map = wideFloor();
    PlayerState shooter = strafingMedium();
    std::optional<InventorySlot> gun_slot;
    for (auto i = 1U; i < toUnderlying(WeaponType::k_count) && !gun_slot; ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (weapon::describe(w).firing.pellets == 0 ||
            weapon::projectile(w) == weapon::ProjectileType::k_none) {
            continue;
        }
        for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                      InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
            Loadout trial{k_suit, shooter.spawn.loadout.weapons};
            if (!weaponFitsLoadout(trial, s, w)) continue;
            trial.weapons[static_cast<std::size_t>(s)] = w;
            if (holdClassForSlot(k_suit, s, trial.weapons) != HoldClass::k_small) continue;
            shooter.spawn.loadout.weapons = trial.weapons;
            shooter.live.slots.magazine_rounds[static_cast<std::size_t>(s)] = magazineRounds(w);
            shooter.live.slots.current = static_cast<std::uint8_t>(s);
            shooter.live.slots.spin_ns = weaponSpinup(w);
            gun_slot = s;
            break;
        }
    }
    ASSERT_TRUE(gun_slot.has_value()) << "the medium has no small-carrier projectile gun";

    std::optional<Launch> const shot =
        launchOf(shooter, map, ActionKind::k_fire, [](int, PlayerState const& p) {
            PlayerInputState in = jettingRight(p);
            in.controls.fire_held = true;
            in.intents.fire_pressed = true;
            return in;
        });
    ASSERT_TRUE(shot.has_value()) << "the gun never fired";
    EXPECT_GE(moved(shot->author), 100.0 * mm) << "setup: the shooter must move";
    PlayerState const ego = drawnEgo(shot->author);
    Vec3<Length> const muzzle =
        muzzlePoint(ego, weaponAimOf(ego), shot->round.spawn.id & 0xFFFF'FFFFU);
    expectWithinAMillimetre(muzzle, shot->round.live.prev_position);
    expectWithinAMillimetre(muzzle, shot->fire.position);
}

TEST(MuzzleOriginFrameSceneSmokeTest, AStrafingMediumsGrenadeLeavesTheThrowOriginDrawnAtTheStart) {
    GameMap const map = wideFloor();
    PlayerState shooter = strafingMedium();
    WeaponType grenade = WeaponType::k_none;
    for (auto i = 1U; i < toUnderlying(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (armItemForWeapon(w) == ArmItem::k_grenade &&
            weapon::projectile(w) != weapon::ProjectileType::k_none &&
            weaponFitsLoadout(Loadout{k_suit, shooter.spawn.loadout.weapons}, InventorySlot::k_arm,
                              w)) {
            grenade = w;
            break;
        }
    }
    ASSERT_NE(grenade, WeaponType::k_none);
    shooter.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = grenade;
    shooter.spawn.arm_weapon = grenade;
    shooter.live.arm.item = armItemForWeapon(grenade);
    shooter.live.arm.items_ready = armCapacity(k_suit, shooter.live.arm.item);

    std::optional<Launch> const thrown =
        launchOf(shooter, map, ActionKind::k_arm_throw, [](int t, PlayerState const& p) {
            PlayerInputState in = jettingRight(p);
            in.intents.throw_held = t < 20;
            return in;
        });
    ASSERT_TRUE(thrown.has_value()) << "the grenade was never thrown";
    EXPECT_GE(moved(thrown->author), 100.0 * mm) << "setup: the thrower must move";
    PlayerState const ego = drawnEgo(thrown->author);
    Vec3<Length> const origin = throwOrigin(ego, weaponAimOf(ego).frame);
    expectWithinAMillimetre(origin, thrown->round.live.prev_position);
    expectWithinAMillimetre(origin, thrown->fire.position);
}

}  // namespace
}  // namespace unbound
