/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The drawn hands through an interrupted switch, end to end (animation/hand_follow.hpp): a medium
// agent stepped through stepWorld, its presentation folded every step as the app folds it, the
// hand follower resolved at 60 Hz and its result passed as `motion.hand_follow`.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/hand_follow.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/magazine.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_agent = 7;
constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_frame_60 = 16'666'667;

PlayerState const* agentIn(WorldState const& world) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_agent) return &a;
    }
    return nullptr;
}

// One stepped tick: the agent's state and its folded presentation.
struct Tick {
    std::int64_t ns = 0;
    PlayerState state;
    AgentPresentation presentation;
};

Vec3<double> mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

bool same(Vec3<Length> const& a, Vec3<Length> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

Vec3<double> inChest(BoneFrame const& c, Vec3<double> const& v) {
    return {dot(v, c.right), dot(v, c.forward), dot(v, c.up)};
}

// A medium with the layout loadout (side arm, chaingun S on the small and the medium carrier) on
// its small gun selects the medium gun, and 50 ms after that switch the side arm.
TEST(HandFollowSmokeTest, AMediumSwitchingSmallMediumSideArmDrawsItsHandsWithinTheBound) {
    std::optional<TubeLayoutState> const l = tubeLayoutState(
        suit::SuitType::k_medium, StowSlot::k_medium, weapon::WeaponType::k_chaingun_s);
    ASSERT_TRUE(l.has_value());
    PlayerState agent = l->state;
    std::optional<InventorySlot> side;
    std::optional<InventorySlot> small;
    std::optional<InventorySlot> medium;
    for (std::size_t i = 1; i < k_inventory_slot_count; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        if (slot == InventorySlot::k_arm || !suitHasSlot(agent.spawn.suit_type, slot) ||
            agent.spawn.loadout.weapons[i] == weapon::WeaponType::k_none) {
            continue;
        }
        std::optional<StowSlot> const t = tubeSlotOf(agent, slot);
        if (!t.has_value() && !side) side = slot;
        if (t == StowSlot::k_small && !small) small = slot;
        if (t == StowSlot::k_medium && !medium) medium = slot;
    }
    ASSERT_TRUE(side && small && medium) << "test setup: side arm, small and medium gun";

    GameMap const map = flatFloor();
    agent.spawn.agent_id = k_agent;
    agent.live.vitals.energy = suit::describe(agent.spawn.suit_type).energy;
    agent.live.vitals.armor = suit::describe(agent.spawn.suit_type).armor;
    agent.live.body.grounded = true;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        agent.live.slots.magazine_rounds[i] = magazineRounds(agent.spawn.loadout.weapons[i]);
    }
    agent.live.slots.current = static_cast<std::uint8_t>(*small);
    WorldState world;
    world.agents.push_back(agent);
    AgentPresentation presentation;

    // Step: settle, select the medium gun, and the side arm 50 ms after that switch's stamp.
    std::vector<Tick> ticks;
    std::optional<std::int64_t> s1;
    std::optional<std::int64_t> s2;
    bool side_asked = false;
    for (int t = 0; t < 600; ++t) {
        PlayerInputState in;
        std::int64_t const next_ns = toNanos(world.tick) + k_physics_tick_ns;
        if (t == 30) in.intents.select_slot = static_cast<std::uint8_t>(*medium);
        if (s1 && !side_asked && next_ns >= *s1 + 50 * k_ms) {
            in.intents.select_slot = static_cast<std::uint8_t>(*side);
            side_asked = true;
        }
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldState const next = stepWorld(world, wi, map, nullptr, nullptr);
        presentation =
            foldPresentation(presentation, *agentIn(world), *agentIn(next), nullptr, next.tick);
        world = next;
        PlayerState const& s = *agentIn(world);
        auto const current = static_cast<InventorySlot>(s.live.slots.current);
        if (!s1 && current == *medium) s1 = toNanos(*s.live.slots.switched_at);
        if (!s2 && current == *side) s2 = toNanos(*s.live.slots.switched_at);
        ticks.push_back(Tick{toNanos(world.tick), s, presentation});
        if (s2 && toNanos(world.tick) > *s2 + 400 * k_ms) break;
    }
    ASSERT_TRUE(s1.has_value()) << "the medium gun was never selected";
    ASSERT_TRUE(s2.has_value()) << "the side arm was never selected";
    ASSERT_GE(*s2 - *s1, 50 * k_ms);
    ASSERT_LT(*s2 - *s1, 50 * k_ms + 2 * k_physics_tick_ns) << "the second switch interrupts";

    // Draw at 60 Hz: the state of the last tick at or before each frame.
    auto const state_at = [&](std::int64_t pose_ns) -> Tick const& {
        Tick const* best = &ticks.front();
        for (Tick const& k : ticks) {
            if (k.ns <= pose_ns) best = &k;
        }
        return *best;
    };
    HandFollowHold hold;
    int frames_beyond = 0;
    int frames_checked_after = 0;
    std::int64_t const first = std::max(ticks.front().ns, *s1 - 100 * k_ms);
    for (std::int64_t pose = first; pose <= ticks.back().ns; pose += k_frame_60) {
        Tick const& k = state_at(pose);
        TickPoint const now = tickFromNanos(pose);
        WeaponAim const aim = weaponAimOf(k.state);
        std::optional<HandFollowHoldEntry> const before =
            hold.contains(k_agent) ? std::optional{hold.at(k_agent)} : std::nullopt;
        std::optional<HandOffsets> const out =
            resolveHandFollow(hold, k.state, aim, now, {}, k.presentation, pose);
        pruneHandFollowHold(hold);
        EXPECT_EQ(heldHandFollow(hold, k_agent), out);
        BodyMotion motion;
        motion.hand_follow = heldHandFollow(hold, k_agent);
        HumanArmPoses const drawn = humanArmPoses(k.state, aim, now, motion, k.presentation);
        HumanArmPoses const plain = humanArmPoses(k.state, aim, now, {}, k.presentation);
        std::array<ChestHand, 2> const a =
            authoredChestHands(k.state, aim, now, {}, k.presentation);
        BoneFrame const c =
            torsoSkeletonPose(k.state, aim.frame, {}).bones[toUnderlying(Bone::k_chest)];
        HandOffset const o = out ? out->right : HandOffset{};
        SCOPED_TRACE("frame at " + std::to_string(pose - *s1) + " ns after the first switch");

        // The solved right palm is the authored one plus the offset (chest frame).
        Vec3<double> const drawn_palm =
            inChest(c, mmOf(palmCenter(k.state.spawn.suit_type, drawn.right) - c.origin));
        Vec3<double> const want = a[1].palm + o.palm;
        EXPECT_NEAR(drawn_palm.x, want.x, 0.01);
        EXPECT_NEAR(drawn_palm.y, want.y, 0.01);
        EXPECT_NEAR(drawn_palm.z, want.z, 0.01);

        if (before.has_value() && before->valid && hold.at(k_agent).valid) {
            // The documented bound: the capped sub-steps plus the floor.
            std::optional<TickPoint> const stamp = k.state.live.slots.switched_at;
            bool const new_stamp = stamp.has_value() && stamp != before->switched_at;
            std::int64_t const from = new_stamp ? toNanos(*stamp) : before->last_ns;
            double capped = 0.0;
            ChestHand prev =
                authoredChestHands(k.state, aim, tickFromNanos(from), {}, k.presentation)[1];
            for (std::int64_t t = from; t < pose;) {
                std::int64_t const end = std::min(t + k_hand_follow_substep_ns, pose);
                double const h = static_cast<double>(end - t) * 1e-6;
                ChestHand const next =
                    authoredChestHands(k.state, aim, tickFromNanos(end), {}, k.presentation)[1];
                capped +=
                    std::min(magnitude(next.palm - prev.palm), k_hand_follow_jump_mm_per_ms * h);
                prev = next;
                t = end;
            }
            double const dt = static_cast<double>(pose - before->last_ns) * 1e-6;
            double const bound = capped + k_hand_follow_floor_mm_per_ms * dt;
            Vec3<double> const drawn_before = before->authored[1].palm + before->offsets.right.palm;
            EXPECT_LE(magnitude(want - drawn_before), bound + 1e-6);
            if (magnitude(a[1].palm - before->authored[1].palm) > bound + 1.0) ++frames_beyond;
        }

        if (pose >= *s2 + 200 * k_ms) {
            ++frames_checked_after;
            EXPECT_FALSE(out.has_value());
            EXPECT_TRUE(same(palmCenter(k.state.spawn.suit_type, drawn.left),
                             palmCenter(k.state.spawn.suit_type, plain.left)));
            EXPECT_TRUE(same(palmCenter(k.state.spawn.suit_type, drawn.right),
                             palmCenter(k.state.spawn.suit_type, plain.right)));
        }
    }
    EXPECT_GT(frames_beyond, 0) << "the authored right palm never jumped further than the bound";
    EXPECT_GT(frames_checked_after, 0);
}

}  // namespace
}  // namespace unbound
