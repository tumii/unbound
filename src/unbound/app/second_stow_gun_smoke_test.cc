/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld and foldWorldPresentation as the app runs them: a heavy with
// sword, chaingun S, impaler M, pistol, mortar and the railgun on the arm selects the medium tube
// gun, the large slot (the medium gun kept in the carry) and the pistol, all within one switch
// time, so both tube guns run their stow paths at once. Sampled every 10 ms, each tube gun on a
// stow path is drawn on that path (`tubeOutgoingPoseOn` at its fraction), never at its stow.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/animation/hand_carry.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_slot.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_id = 4;
constexpr suit::SuitType k_suit = suit::SuitType::k_heavy;
constexpr std::int64_t k_sample_ns = 10'000'000;
constexpr int k_ticks_per_second = static_cast<int>(1'000'000'000 / k_physics_tick_ns);

struct Scene {
    GameMap map = flatFloor();
    WorldState world;
    WorldPresentation presentation;
    InventorySlot small = InventorySlot::k_melee;
    InventorySlot medium = InventorySlot::k_melee;
    InventorySlot large = InventorySlot::k_melee;
    InventorySlot pistol = InventorySlot::k_melee;
};

Scene makeScene() {
    Scene s;
    PlayerState a;
    a.spawn.agent_id = k_id;
    a.spawn.suit_type = k_suit;
    a.spawn.loadout.weapons = {WeaponType::k_sword,     WeaponType::k_chaingun_s,
                               WeaponType::k_impaler_m, WeaponType::k_pistol,
                               WeaponType::k_mortar,    WeaponType::k_railgun};
    EXPECT_TRUE(validateLoadout(Loadout{k_suit, a.spawn.loadout.weapons}));
    a.live.arm.items_ready = armCapacity(k_suit, a.live.arm.item);
    a.live.vitals.energy = suit::describe(k_suit).energy;
    a.live.vitals.armor = suit::describe(k_suit).armor;
    a.live.body.grounded = true;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        a.live.slots.magazine_rounds[i] = magazineRounds(a.spawn.loadout.weapons[i]);
        auto const slot = static_cast<InventorySlot>(i);
        if (slot < InventorySlot::k_weapon_1 || slot > InventorySlot::k_weapon_4) continue;
        WeaponType const w = a.spawn.loadout.weapons[i];
        std::optional<StowSlot> const t = tubeSlotOf(a, slot);
        if (t == StowSlot::k_small) s.small = slot;
        if (t == StowSlot::k_medium) s.medium = slot;
        if (w == WeaponType::k_mortar) s.large = slot;
        if (w == WeaponType::k_pistol) s.pistol = slot;
    }
    EXPECT_NE(s.small, InventorySlot::k_melee);
    EXPECT_NE(s.medium, InventorySlot::k_melee);
    EXPECT_NE(s.large, InventorySlot::k_melee);
    EXPECT_NE(s.pistol, InventorySlot::k_melee);
    EXPECT_TRUE(robotCarried(k_suit, a.spawn.loadout.weapons, s.large));
    a.live.slots.current = static_cast<std::uint8_t>(s.small);
    s.world.agents.push_back(a);
    return s;
}

void step(Scene& s, std::optional<InventorySlot> select) {
    PlayerInputState in;
    in.controls.tick = s.world.tick + k_physics_tick_ns * ns;
    if (select) in.intents.select_slot = static_cast<std::uint8_t>(*select);
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(in));
    WorldStepEvents events;
    WorldState const next = stepWorld(s.world, wi, s.map, nullptr, &events);
    s.presentation = foldWorldPresentation(s.presentation, s.world, next, events);
    s.world = next;
}

// Checks every tube gun on a stow path at `world.tick`; returns how many are.
int checkStowGuns(Scene const& s) {
    PlayerState const& a = s.world.agents.front();
    AgentPresentation const pres = presentationOf(s.presentation, k_id);
    WeaponAim const aim = weaponAimOf(a);
    TubeGunPaths const g = tubeGunPaths(a, s.world.tick, pres);
    auto const boxes = weaponBoxPoses(a, aim, s.world.tick, {}, pres);
    int stowing = 0;
    for (std::optional<TubeGunPath> const& x : {g.outgoing, g.outgoing_other}) {
        if (!x) continue;
        ++stowing;
        SCOPED_TRACE(static_cast<int>(x->slot));
        std::optional<TubeSwitchKeys> const keys = tubeSwitchKeys(
            k_suit, x->stow, a.spawn.loadout.weapons[static_cast<std::size_t>(x->slot)]);
        EXPECT_TRUE(keys.has_value());
        auto const& box = boxes[static_cast<std::size_t>(x->slot)];
        EXPECT_TRUE(box.has_value());
        if (!keys || !box) continue;
        std::optional<WeaponBoxPose> const start =
            x->from_carry ? std::optional<WeaponBoxPose>{handCarryPose(a, aim, x->slot)}
                          : std::nullopt;
        WeaponBoxPose const path = tubeOutgoingPoseOn(a, aim, x->slot, *keys, x->p, {}, start).box;
        EXPECT_LE(magnitude(path.center - box->center), 0.01 * mm) << "p " << x->p;
        EXPECT_LE(magnitude(path.half_extents - box->half_extents), 0.01 * mm) << "p " << x->p;
        if (x->p < k_hand_back_end) {
            WeaponBoxPose const stow = tubeStowPose(a, aim, x->slot);
            EXPECT_GT(magnitude(stow.center - box->center), 1.0 * mm)
                << "on the hands' legs the gun is off its stow, p " << x->p;
        }
    }
    return stowing;
}

TEST(SecondStowGunSmokeTest, BothStowingTubeGunsStayOnTheirPaths) {
    Scene s = makeScene();
    for (int t = 0; t < k_ticks_per_second; ++t) step(s, std::nullopt);
    auto const d =
        static_cast<int>(toNanos(suit::describe(k_suit).slot_switch_duration) / k_physics_tick_ns);
    int const gap = std::max(1, d / 4);
    int switches = 0;
    int two = 0;
    int samples = 0;
    std::int64_t last_bucket = -1;
    // Steps one tick and checks the stowing guns whenever a new 10 ms has begun.
    auto advance = [&](std::optional<InventorySlot> select) {
        std::optional<TickPoint> const was = s.world.agents.front().live.slots.switched_at;
        step(s, select);
        if (select && s.world.agents.front().live.slots.switched_at != was) ++switches;
        std::int64_t const bucket = toNanos(s.world.tick) / k_sample_ns;
        if (bucket == last_bucket) return;
        last_bucket = bucket;
        ++samples;
        if (checkStowGuns(s) == 2) ++two;
    };
    for (InventorySlot const to : {s.medium, s.large, s.pistol}) {
        advance(to);
        for (int t = 1; t < gap; ++t) advance(std::nullopt);
    }
    ASSERT_EQ(switches, 3) << "every select starts a switch";
    ASSERT_EQ(s.world.agents.front().live.slots.current, static_cast<std::uint8_t>(s.pistol));
    for (int t = 0; t < k_ticks_per_second; ++t) advance(std::nullopt);
    EXPECT_GT(samples, 0);
    EXPECT_GT(two, 0) << "both tube guns were on their stow paths at one sample";
}
}  // namespace
}  // namespace unbound
