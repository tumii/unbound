/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld and foldWorldPresentation as the app runs them, with the arm
// follower resolved at 60 Hz as the renderer draws: a heavy draws a tube gun. The drawn utility arm
// (`armPose` with `motion.utility_arm = heldArmFollow(...)`) never turns its hand segment further
// between frames than `resolveArmFollow`'s `allowed`, and is on the idle pose again 400 ms after
// the switch.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/animation/arm_follow.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_id = 3;
constexpr suit::SuitType k_suit = suit::SuitType::k_heavy;
constexpr std::int64_t k_frame_ns = 16'666'667;

struct Scene {
    GameMap map = flatFloor();
    WorldState world;
    WorldPresentation presentation;
    InventorySlot tube = InventorySlot::k_melee;
};

Scene makeScene() {
    Scene s;
    std::optional<TubeLayoutState> layout;
    for (StowSlot const slot : {StowSlot::k_small, StowSlot::k_medium}) {
        for (weapon::WeaponType const gun : tubeSlotGuns(k_suit, slot)) {
            if (!layout) layout = tubeLayoutState(k_suit, slot, gun);
        }
    }
    EXPECT_TRUE(layout.has_value());
    PlayerState a;
    a.spawn.agent_id = k_id;
    a.spawn.suit_type = k_suit;
    a.spawn.loadout.weapons = layout->state.spawn.loadout.weapons;
    a.live.arm.items_ready = armCapacity(k_suit, a.live.arm.item);
    a.live.vitals.energy = suit::describe(k_suit).energy;
    a.live.vitals.armor = suit::describe(k_suit).armor;
    a.live.body.grounded = true;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        a.live.slots.magazine_rounds[i] = magazineRounds(a.spawn.loadout.weapons[i]);
    }
    a.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    s.tube = layout->slot;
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

Vec3<double> mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief The hand segment of `p` in the chest frame of `state`'s torso.
Vec3<double> handInChest(ArmPose const& p, PlayerState const& state, WeaponAim const& aim) {
    BoneFrame const q =
        torsoSkeletonPose(state, aim.frame, BodyMotion{}).bones[toUnderlying(Bone::k_chest)];
    Vec3<double> w = mmOf(p.joint[3] - p.joint[2]);
    w = w / magnitude(w);
    return {dot(w, q.right), dot(w, q.forward), dot(w, q.up)};
}

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::atan2(magnitude(cross(a, b)), dot(a, b));
}

TEST(ArmLiftTurnSmokeTest, TheDrawnArmTurnsThroughATubeSwitchWithinAllowedAndEndsOnIdle) {
    Scene s = makeScene();
    int const settle_ticks = static_cast<int>(1'000'000'000 / k_physics_tick_ns);
    for (int t = 0; t < settle_ticks; ++t) step(s, std::nullopt);

    ArmFollowHold hold;
    std::optional<std::int64_t> last_ns;
    std::optional<Vec3<double>> last_hand;
    double last_rate = 0.0;
    std::optional<std::int64_t> switched_ns;
    double most_turn = 0.0;
    bool checked_end = false;
    std::int64_t next_frame = toNanos(s.world.tick);
    bool selected = false;
    for (int t = 0; t < 2 * settle_ticks && !checked_end; ++t) {
        step(s, selected ? std::nullopt : std::optional<InventorySlot>{s.tube});
        selected = true;
        PlayerState const& a = s.world.agents.front();
        if (!switched_ns && a.live.slots.switched_at)
            switched_ns = toNanos(*a.live.slots.switched_at);
        std::int64_t const pose_ns = toNanos(s.world.tick);
        if (pose_ns < next_frame) continue;
        next_frame += k_frame_ns;

        // One drawn frame, as the renderer draws it.
        TickPoint const now = s.world.tick;
        WeaponAim const aim = weaponAimOf(a);
        AgentPresentation const pres = presentationOf(s.presentation, k_id);
        std::optional<std::array<Vec3<double>, 3>> const r =
            resolveArmFollow(hold, a, aim, now, {}, BodyMotion{}, pres, {}, pose_ns);
        BodyMotion motion;
        if (std::optional<std::array<Vec3<double>, 3>> const held = heldArmFollow(hold, k_id)) {
            motion.utility_arm = UtilityArmDirections{*held};
        }
        ArmPose const drawn = armPose(a, aim, now, {}, motion, pres);
        Vec3<double> const hand = handInChest(drawn, a, aim);
        double const rate = armAuthoredRate(a, now, {}, {});
        if (last_ns) {
            double const dt = static_cast<double>(pose_ns - *last_ns) * 1e-9;
            bool const lifting = tubeLiftWeight(a, now, pres) > 0.0;
            double const allowed =
                dt * std::max(std::max(last_rate, rate) + k_arm_follow_floor_rad_s,
                              lifting ? k_switch_lift_turn_rad_s : 0.0);
            double const turned = angleBetween(*last_hand, hand);
            most_turn = std::max(most_turn, turned);
            EXPECT_LE(turned, allowed + 1e-6) << "at " << pose_ns << " ns";
        }
        if (switched_ns && pose_ns - *switched_ns >= 400'000'000) {
            EXPECT_FALSE(r.has_value()) << "on the idle pose 400 ms after the switch";
            ArmPose const authored = armPose(a, aim, now, {}, BodyMotion{}, pres);
            EXPECT_LT(angleBetween(handInChest(authored, a, aim), hand), 1e-9);
            checked_end = true;
        }
        last_ns = pose_ns;
        last_hand = hand;
        last_rate = rate;
    }
    ASSERT_TRUE(switched_ns.has_value()) << "the select starts a switch";
    EXPECT_TRUE(checked_end);
    EXPECT_GT(most_turn, 0.0) << "the switch lifts the drawn arm";
}

}  // namespace
}  // namespace unbound
