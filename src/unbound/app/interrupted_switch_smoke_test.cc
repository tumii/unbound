/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld and foldWorldPresentation as the app runs them: a medium
// with two tube guns selects the other tube gun, back, and the side arm a few ticks apart. Over
// the next second no tube gun's box centre (`weaponBoxPoses`) moves further in one tick than the
// same guns move in one tick on an uninterrupted switch.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_id = 3;
constexpr suit::SuitType k_suit = suit::SuitType::k_medium;
constexpr int k_ticks_per_second = static_cast<int>(1'000'000'000 / k_physics_tick_ns);

struct Scene {
    GameMap map = flatFloor();
    WorldState world;
    WorldPresentation presentation;
    InventorySlot side = InventorySlot::k_melee;
    std::array<InventorySlot, 2> tube{InventorySlot::k_melee, InventorySlot::k_melee};
};

Scene makeScene() {
    Scene s;
    std::optional<TubeLayoutState> const l =
        tubeLayoutState(k_suit, StowSlot::k_medium, weapon::WeaponType::k_chaingun_m);
    EXPECT_TRUE(l.has_value());
    PlayerState a;
    a.spawn.agent_id = k_id;
    a.spawn.suit_type = k_suit;
    a.spawn.loadout.weapons = l->state.spawn.loadout.weapons;
    a.live.arm.items_ready = armCapacity(k_suit, a.live.arm.item);
    a.live.vitals.energy = suit::describe(k_suit).energy;
    a.live.vitals.armor = suit::describe(k_suit).armor;
    a.live.body.grounded = true;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        a.live.slots.magazine_rounds[i] = magazineRounds(a.spawn.loadout.weapons[i]);
    }
    for (auto i = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
         i <= static_cast<std::uint8_t>(InventorySlot::k_weapon_4); ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        if (a.spawn.loadout.weapons[i] == weapon::WeaponType::k_none) continue;
        std::optional<StowSlot> const t = tubeSlotOf(a, slot);
        if (!t.has_value()) {
            if (s.side == InventorySlot::k_melee) s.side = slot;
        } else if (s.tube[static_cast<std::size_t>(*t)] == InventorySlot::k_melee) {
            s.tube[static_cast<std::size_t>(*t)] = slot;
        }
    }
    EXPECT_NE(s.side, InventorySlot::k_melee);
    EXPECT_NE(s.tube[0], InventorySlot::k_melee);
    EXPECT_NE(s.tube[1], InventorySlot::k_melee);
    a.live.slots.current = static_cast<std::uint8_t>(s.tube[0]);
    s.world.agents.push_back(a);
    return s;
}

// One tick, selecting `select` when given; returns the largest centre step of a tube gun.
Length step(Scene& s, std::optional<InventorySlot> select) {
    PlayerState const& before = s.world.agents.front();
    WeaponAim const aim_before = weaponAimOf(before);
    AgentPresentation const pres_before = presentationOf(s.presentation, k_id);
    auto const boxes_before = weaponBoxPoses(before, aim_before, s.world.tick, {}, pres_before);

    PlayerInputState in;
    in.controls.tick = s.world.tick + k_physics_tick_ns * ns;
    if (select) in.intents.select_slot = static_cast<std::uint8_t>(*select);
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(in));
    WorldStepEvents events;
    WorldState const next = stepWorld(s.world, wi, s.map, nullptr, &events);
    s.presentation = foldWorldPresentation(s.presentation, s.world, next, events);
    s.world = next;

    PlayerState const& after = s.world.agents.front();
    // The same aim for both samples: only the switch moves the gun.
    auto const boxes_after =
        weaponBoxPoses(after, aim_before, s.world.tick, {}, presentationOf(s.presentation, k_id));
    Length most = 0.0 * mm;
    for (InventorySlot const t : s.tube) {
        auto const i = static_cast<std::size_t>(t);
        if (!boxes_before[i] || !boxes_after[i]) continue;
        most = std::max(most, magnitude(boxes_after[i]->center - boxes_before[i]->center));
    }
    return most;
}

TEST(InterruptedSwitchSmokeTest, NoTubeGunJumpsWhenSwitchesInterruptEachOther) {
    // Uninterrupted reference: small -> medium, a second, medium -> small, a second.
    Scene ref = makeScene();
    for (int t = 0; t < k_ticks_per_second; ++t) step(ref, std::nullopt);
    Length bound = 0.0 * mm;
    for (InventorySlot const to : {ref.tube[1], ref.tube[0]}) {
        bound = std::max(bound, step(ref, to));
        for (int t = 1; t < k_ticks_per_second; ++t)
            bound = std::max(bound, step(ref, std::nullopt));
    }
    ASSERT_GT(bound, 0.0 * mm);

    Scene s = makeScene();
    for (int t = 0; t < k_ticks_per_second; ++t) step(s, std::nullopt);
    std::vector<std::optional<InventorySlot>> const plan = {
        s.tube[1], std::nullopt, std::nullopt, s.tube[0], std::nullopt, std::nullopt, s.side};
    std::vector<TickPoint> stamps;
    Length most = 0.0 * mm;
    for (std::optional<InventorySlot> const sel : plan) {
        most = std::max(most, step(s, sel));
        std::optional<TickPoint> const at = s.world.agents.front().live.slots.switched_at;
        if (sel && at) stamps.push_back(*at);
    }
    for (int t = 0; t < k_ticks_per_second; ++t) most = std::max(most, step(s, std::nullopt));
    std::ranges::sort(stamps);
    EXPECT_EQ(std::ranges::unique(stamps).size(), 0U);
    EXPECT_EQ(stamps.size(), 3U) << "every select starts a switch";
    EXPECT_EQ(s.world.agents.front().live.slots.current, static_cast<std::uint8_t>(s.side));
    EXPECT_LE(most, bound + 1.0 * mm) << "uninterrupted largest step " << bound;
}

// One tick as the game draws it: step, fold, then the small tube gun's centre at `world.tick`.
Vec3<Length> stepAndSample(Scene& s, std::optional<InventorySlot> select, WeaponAim const& aim) {
    PlayerInputState in;
    in.controls.tick = s.world.tick + k_physics_tick_ns * ns;
    if (select) in.intents.select_slot = static_cast<std::uint8_t>(*select);
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(in));
    WorldStepEvents events;
    WorldState const next = stepWorld(s.world, wi, s.map, nullptr, &events);
    s.presentation = foldWorldPresentation(s.presentation, s.world, next, events);
    s.world = next;
    auto const boxes = weaponBoxPoses(s.world.agents.front(), aim, s.world.tick, {},
                                      presentationOf(s.presentation, k_id));
    auto const& box = boxes[static_cast<std::size_t>(s.tube[0])];
    EXPECT_TRUE(box.has_value());
    return box ? box->center : Vec3<Length>{};
}

void expectNear(Vec3<Length> const& want, Vec3<Length> const& got, Length tol) {
    EXPECT_LE(magnitude(want - got), tol) << "off by " << magnitude(want - got);
}

TEST(InterruptedSwitchSmokeTest, ASwitchBackHoldsTheGunAtTheStampTickThenRetracesIt) {
    constexpr int k_lead = 4;  // ticks of the first switch before the switch back
    for (int const lead : {1, 2, k_lead}) {
        SCOPED_TRACE(lead);
        Scene a = makeScene();
        for (int t = 0; t < k_ticks_per_second; ++t) step(a, std::nullopt);
        WeaponAim const aim = weaponAimOf(a.world.agents.front());
        Scene b = a;
        // Uninterrupted: small -> medium, sampled at every world.tick.
        std::vector<Vec3<Length>> fwd;
        fwd.push_back(stepAndSample(a, a.tube[1], aim));
        for (int t = 1; t <= lead; ++t) fwd.push_back(stepAndSample(a, std::nullopt, aim));
        // The same, switched back to the small gun `lead` ticks after the first switch.
        std::vector<Vec3<Length>> rev;
        rev.push_back(stepAndSample(b, b.tube[1], aim));
        for (int t = 1; t < lead; ++t) rev.push_back(stepAndSample(b, std::nullopt, aim));
        rev.push_back(stepAndSample(b, b.tube[0], aim));
        ASSERT_EQ(b.world.agents.front().live.slots.current, static_cast<std::uint8_t>(b.tube[0]))
            << "the switch back was accepted";
        // At the stamp tick the interrupted gun is where the uninterrupted run has it.
        expectNear(fwd[static_cast<std::size_t>(lead)], rev.back(), 0.1 * mm);
        // Then it retraces: `j` ticks after the stamp it is where it was `j` ticks before.
        for (int j = 1; j <= lead; ++j) {
            SCOPED_TRACE(j);
            Vec3<Length> const got = stepAndSample(b, std::nullopt, aim);
            expectNear(fwd[static_cast<std::size_t>(lead - j)], got, 0.1 * mm);
        }
    }
}
}  // namespace
}  // namespace unbound
