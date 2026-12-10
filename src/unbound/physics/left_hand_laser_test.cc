/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// stepWorld end to end: the wrist laser (laserShown, look.laser_mark) is off on every tick the left
// hand is busy (kinematics/left_hand.hpp) -- a shotgun break, a pistol magazine change, a draw, a
// melee swing, the speed lance -- and back on its own after a full warm-up. Every count is a
// relation to k_laser_warmup_ns and k_physics_tick_ns, never a tuning literal.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/left_hand.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)
using weapon::WeaponType;

constexpr std::uint64_t k_owner = 3;
constexpr std::uint64_t k_target = 7;
constexpr double k_distance_mm = 10'000.0;
constexpr int k_max_ticks = 2000;
constexpr std::int64_t k_warmup_ticks = toNanos(k_laser_warmup_ns) / k_physics_tick_ns;

constexpr std::size_t idx(InventorySlot s) { return static_cast<std::size_t>(s); }

GameMap floorMap() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

PlayerState agentAt(std::uint64_t id, suit::SuitType suit, double x_mm,
                    SlotWeapons const& weapons) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.team_id = 1;
    p.spawn.suit_type = suit;
    p.spawn.loadout.weapons = weapons;
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s)
        p.live.slots.magazine_rounds[s] = magazineRounds(weapons[s]);
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    Vec3Point<ExactLength> const feet{static_cast<std::int64_t>(x_mm) * mm, 0 * mm, 0 * mm};
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.grounded = true;
    return p;
}

Vec3<Length> capsuleCentre(PlayerState const& p) {
    Vec3<Length> c{p.live.body.position.x, p.live.body.position.y, p.live.body.position.z};
    c.z = c.z + suitCapsule(p.spawn.suit_type).heightMm() / 2.0;
    return c;
}

void aimAt(PlayerState* owner, Vec3<Length> const& point) {
    for (int i = 0; i < 4; ++i) {
        Vec3<Length> const d = point - eyePoint(*owner);
        double const dx = d.x.numerical_value_in(mm);
        double const dy = d.y.numerical_value_in(mm);
        double const dz = d.z.numerical_value_in(mm);
        owner->live.look.view_yaw = yawToQuantum(std::atan2(dy, dx));
        owner->live.look.view_pitch = pitchToQuantum(std::atan2(dz, std::hypot(dx, dy)));
    }
}

// The owner's input on the i-th tick of a phase (i from 0); the laser key is set by the rig.
using OwnerInput = std::function<PlayerInputState(int i)>;

PlayerInputState idle(int /*i*/) { return {}; }

// An owner on the shared idioms of laser_mark_test.cc with a teammate standing on its aim ray.
struct Rig {
    GameMap map = floorMap();
    WorldState world;
    bool laser_key;

    Rig(suit::SuitType suit, SlotWeapons const& weapons, InventorySlot current, bool laser)
        : laser_key(laser) {
        PlayerState owner = agentAt(k_owner, suit, -k_distance_mm / 2.0, weapons);
        owner.live.slots.current = static_cast<std::uint8_t>(current);
        PlayerState const target =
            agentAt(k_target, suit::SuitType::k_medium, k_distance_mm / 2.0, SlotWeapons{});
        aimAt(&owner, capsuleCentre(target));
        world.agents = {owner, target};
    }

    PlayerState const& owner() const {
        for (PlayerState const& a : world.agents) {
            if (a.spawn.agent_id == k_owner) return a;
        }
        ADD_FAILURE() << "owner gone";
        return world.agents.front();
    }
    bool busy() const { return leftHandBusy(owner(), world.tick); }

    void step(PlayerInputState in) {
        WorldInput wi;
        for (PlayerState const& a : world.agents) {
            PlayerInputState i = a.spawn.agent_id == k_owner ? in : PlayerInputState{};
            i.controls.tick = world.tick + k_physics_tick_ns * ns;
            i.controls.view_yaw = a.live.look.view_yaw;
            i.controls.view_pitch = a.live.look.view_pitch;
            i.controls.laser_held =
                (laser_key || in.controls.laser_held) && a.spawn.agent_id == k_owner;
            wi.agent_inputs.push_back(AgentInput(i));
        }
        world = stepWorld(world, wi, map);
    }

    // Steps with `in` until the laser is shown; the mark then names the target.
    void warmUp(OwnerInput const& in) {
        for (int i = 0; i < k_max_ticks; ++i) {
            step(in(i));
            if (laserShown(owner())) {
                EXPECT_EQ(owner().live.look.laser_mark, std::optional<std::uint64_t>{k_target});
                return;
            }
        }
        ADD_FAILURE() << "laser never warmed";
    }

    // Steps with `in`: the first tick must make the hand busy (when `busy_from_first`) and the
    // stretch lasts while it is busy; on every busy tick the laser is off with no mark and
    // `stretch(owner)` agrees with the busy predicate. Then, still stepping with `in`, the laser is
    // off for the first warm-up-ticks - 1 free ticks and on, marking the target, on the next.
    void expectOffWhileBusyThenBack(OwnerInput const& in,
                                    std::function<bool(PlayerState const&)> const& stretch,
                                    char const* what) {
        SCOPED_TRACE(what);
        int i = 0;
        step(in(i++));
        ASSERT_TRUE(busy()) << "the stretch starts on its first tick";
        int busy_ticks = 0;
        while (busy() && busy_ticks < k_max_ticks) {
            ++busy_ticks;
            EXPECT_TRUE(stretch(owner())) << "busy tick " << busy_ticks;
            EXPECT_FALSE(laserShown(owner())) << "busy tick " << busy_ticks;
            EXPECT_FALSE(owner().live.look.laser_mark.has_value()) << "busy tick " << busy_ticks;
            step(in(i++));
        }
        ASSERT_FALSE(busy()) << "the stretch never ended";
        EXPECT_FALSE(stretch(owner())) << "first free tick";
        for (std::int64_t free = 1; free <= k_warmup_ticks; ++free) {
            if (free > 1) step(in(i++));
            ASSERT_FALSE(busy()) << "free tick " << free;
            EXPECT_EQ(laserShown(owner()), free == k_warmup_ticks) << "free tick " << free;
            if (free < k_warmup_ticks) {
                EXPECT_FALSE(owner().live.look.laser_mark.has_value()) << "free tick " << free;
            }
        }
        EXPECT_EQ(owner().live.look.laser_mark, std::optional<std::uint64_t>{k_target});
    }
};

PlayerInputState selecting(InventorySlot s) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(s);
    return in;
}

OwnerInput onFirstTick(PlayerInputState first) {
    return [first](int i) { return i == 0 ? first : PlayerInputState{}; };
}

SlotWeapons mediumShotgunLoadout() {
    SlotWeapons w{};
    w[idx(InventorySlot::k_melee)] = WeaponType::k_sword;
    w[idx(InventorySlot::k_weapon_1)] = WeaponType::k_shotgun;
    w[idx(InventorySlot::k_weapon_2)] = WeaponType::k_chaingun_s;
    w[idx(InventorySlot::k_weapon_3)] = WeaponType::k_chaingun_m;
    w[idx(InventorySlot::k_weapon_4)] = WeaponType::k_none;
    w[idx(InventorySlot::k_arm)] = WeaponType::k_none;
    return w;
}

TEST(LeftHandLaserSmokeTest, AMediumsHeldLaserIsOffThroughTheBreakADrawAndASwing) {
    Rig rig(suit::SuitType::k_medium, mediumShotgunLoadout(), InventorySlot::k_melee, true);
    rig.warmUp(
        [](int i) { return i == 0 ? selecting(InventorySlot::k_weapon_1) : PlayerInputState{}; });
    ASSERT_EQ(rig.owner().live.slots.current, idx(InventorySlot::k_weapon_1));

    PlayerInputState fire;
    fire.intents.fire_pressed = true;
    fire.controls.fire_held = true;
    std::size_t const shotgun = idx(InventorySlot::k_weapon_1);
    rig.expectOffWhileBusyThenBack(
        onFirstTick(fire),
        [shotgun](PlayerState const& p) {
            return p.live.slots.cooldown_remaining[shotgun] > 0 * ns;
        },
        "shotgun break");

    rig.expectOffWhileBusyThenBack(
        onFirstTick(selecting(InventorySlot::k_weapon_3)),
        [&rig](PlayerState const& p) { return slotSwitchInProgress(p, rig.world.tick); },
        "draw of chaingun M");
    ASSERT_EQ(rig.owner().live.slots.current, idx(InventorySlot::k_weapon_3));

    PlayerInputState melee;
    melee.intents.melee_pressed = true;
    melee.controls.melee_held = true;
    rig.expectOffWhileBusyThenBack(
        onFirstTick(melee),
        [](PlayerState const& p) { return p.live.melee.swing_remaining_ns > 0 * ns; },
        "melee swing");
}

TEST(LeftHandLaserSmokeTest, EverySuitsHeldLaserIsOffThroughAPistolMagazineChange) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        SlotWeapons w = mediumShotgunLoadout();
        w[idx(InventorySlot::k_weapon_1)] = WeaponType::k_pistol;
        w[idx(InventorySlot::k_weapon_2)] = WeaponType::k_none;
        w[idx(InventorySlot::k_weapon_3)] = WeaponType::k_none;
        Rig rig(suit, w, InventorySlot::k_weapon_1, true);
        std::size_t const pistol = idx(InventorySlot::k_weapon_1);
        rig.world.agents[0].live.slots.magazine_rounds[pistol] =
            magazineRounds(WeaponType::k_pistol) - 1;
        ASSERT_GT(magazineRounds(WeaponType::k_pistol), 1);
        rig.warmUp(idle);

        PlayerInputState reload;
        reload.intents.reload_pressed = true;
        rig.expectOffWhileBusyThenBack(
            onFirstTick(reload),
            [pistol](PlayerState const& p) {
                return p.live.slots.magazine_reload_remaining[pistol] > 0 * ns;
            },
            "pistol magazine change");
    }
}

TEST(LeftHandLaserSmokeTest, AHeavysAlwaysOnLargeLaserIsOffWhileTheSpeedLanceIsOut) {
    SlotWeapons w{};
    w[idx(InventorySlot::k_melee)] = WeaponType::k_speed_lance;
    w[idx(InventorySlot::k_weapon_1)] = WeaponType::k_shotgun;
    w[idx(InventorySlot::k_weapon_2)] = WeaponType::k_chaingun_s;
    w[idx(InventorySlot::k_weapon_3)] = WeaponType::k_disc_launcher_m;
    w[idx(InventorySlot::k_weapon_4)] = WeaponType::k_mortar;
    w[idx(InventorySlot::k_arm)] = WeaponType::k_none;
    Rig rig(suit::SuitType::k_heavy, w, InventorySlot::k_weapon_1, false);
    rig.warmUp([](int i) {
        if (i == 0) return selecting(InventorySlot::k_weapon_4);
        PlayerInputState in;
        in.controls.laser_held = i == 1;
        return in;
    });
    ASSERT_TRUE(guidedCarrierCurrent(rig.owner()));
    ASSERT_TRUE(rig.owner().live.look.guided);

    constexpr int k_held_ticks = 3 * static_cast<int>(k_warmup_ticks);
    rig.expectOffWhileBusyThenBack(
        [](int i) {
            PlayerInputState in;
            in.controls.melee_held = i < k_held_ticks;
            in.intents.melee_pressed = i == 0;
            return in;
        },
        [](PlayerState const& p) { return speedLanceOut(p); }, "speed lance out");
    EXPECT_TRUE(guidedCarrierCurrent(rig.owner()));
}

}  // namespace
}  // namespace unbound
