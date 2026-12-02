/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// hand_target.hpp's liftElbowHint and human_arm_pose.hpp's incoming tube elbow rule ("Elbow:"):
// while a tube brings the gun to the right hip the right elbow bends out, then turns straight back
// for the hand-over, continuously; over every suit, slot and gun of `tubeSlotGuns`.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};
constexpr std::array k_slots{StowSlot::k_small, StowSlot::k_medium};
constexpr double k_sample_ms = 0.25;
// The test contract's continuity bounds per 0.25 ms sample.
constexpr Length k_max_elbow_step = 40.0 * mm;
constexpr Length k_max_wrist_step = 10.0 * mm;

// --- detail::liftElbowHint ---

// A right-handed chest frame (cross(right, forward) == up) turned by `yaw` about world z, then
// pitched by `pitch` about its right axis.
BoneFrame turnedChest(double yaw, double pitch) {
    Vec3<double> const right{std::cos(yaw), std::sin(yaw), 0.0};
    Vec3<double> const flat_forward{-std::sin(yaw), std::cos(yaw), 0.0};
    Vec3<double> const z{0.0, 0.0, 1.0};
    BoneFrame chest;
    chest.origin = Vec3<Length>{120.0 * mm, -40.0 * mm, 1300.0 * mm};
    chest.right = right;
    chest.forward = flat_forward * std::cos(pitch) + z * std::sin(pitch);
    chest.up = cross(chest.right, chest.forward);
    return chest;
}

TEST(LiftElbowHintTest, IsTheChestsRightOnTheRestAndEveryTurnedChest) {
    constexpr double k_deg = 3.14159265358979323846 / 180.0;
    for (double const yaw_deg : {0.0, 37.0, 90.0, 180.0, -125.0}) {
        for (double const pitch_deg : {-30.0, 0.0, 30.0}) {
            SCOPED_TRACE("yaw " + std::to_string(yaw_deg) + " pitch " + std::to_string(pitch_deg));
            BoneFrame const chest = turnedChest(yaw_deg * k_deg, pitch_deg * k_deg);
            Vec3<double> const got = detail::liftElbowHint(chest);
            EXPECT_NEAR(magnitude(got), 1.0, 1e-12);
            EXPECT_NEAR(got.x, chest.right.x, 1e-12);
            EXPECT_NEAR(got.y, chest.right.y, 1e-12);
            EXPECT_NEAR(got.z, chest.right.z, 1e-12);
        }
    }
}

// --- humanArmPoses on the incoming tube leg ---

std::string label(suit::SuitType suit, StowSlot slot, weapon::WeaponType gun) {
    return std::string(suit::name(suit)) + " slot " + std::to_string(static_cast<int>(slot)) +
           " gun " + std::to_string(static_cast<int>(gun));
}

struct Incoming {
    suit::SuitType suit;
    StowSlot slot;
    weapon::WeaponType gun;
    PlayerState state;
    AgentPresentation presentation;
};

// Every suit, slot and gun: the layout state drawn from melee to the gun's slot at `k_now`.
std::vector<Incoming> incomingCases() {
    std::vector<Incoming> out;
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                std::optional<TubeLayoutState> const l = tubeLayoutState(suit, slot, gun);
                if (!l.has_value()) continue;
                Incoming c{suit, slot, gun, l->state, {}};
                c.state.live.slots.current = static_cast<std::uint8_t>(l->slot);
                c.state.live.slots.switched_at = k_now;
                c.presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
                out.push_back(c);
            }
        }
    }
    return out;
}

WeaponAim forwardAim(PlayerState const& state) {
    Vec3<double> const view{0.0, 1.0, 0.0};
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

TickPoint atMs(double ms) { return k_now + static_cast<std::int64_t>(std::llround(ms * 1e6)) * ns; }

double switchMs(suit::SuitType suit) {
    return static_cast<double>(toNanos(suit::describe(suit).slot_switch_duration)) / 1e6;
}

// The unit bend offset of `arm`: the elbow minus its projection on the shoulder-wrist line.
std::optional<Vec3<double>> bendOffset(HumanArmPose const& arm) {
    Vec3<double> const sw{(arm.wrist.x - arm.shoulder.x).numerical_value_in(mm),
                          (arm.wrist.y - arm.shoulder.y).numerical_value_in(mm),
                          (arm.wrist.z - arm.shoulder.z).numerical_value_in(mm)};
    Vec3<double> const se{(arm.elbow.x - arm.shoulder.x).numerical_value_in(mm),
                          (arm.elbow.y - arm.shoulder.y).numerical_value_in(mm),
                          (arm.elbow.z - arm.shoulder.z).numerical_value_in(mm)};
    if (magnitude(sw) < 1e-9) return std::nullopt;
    Vec3<double> const axis = normalized(sw);
    Vec3<double> const off = se - axis * dot(se, axis);
    if (magnitude(off) < 1e-6) return std::nullopt;
    return normalized(off);
}

// The hold class (`k_tube_lift_hint_out_share <= s < k_tube_lift_hint_back_share`, `s = p_in /
// k_tube_in_end`): the right elbow bends outward (the layout chest's right is world +x).
TEST(TubeLiftElbowTest, OnTheHoldShareTheRightElbowBendsOutward) {
    int checked = 0;
    for (Incoming const& c : incomingCases()) {
        SCOPED_TRACE(label(c.suit, c.slot, c.gun));
        WeaponAim const aim = forwardAim(c.state);
        double const leg_ms = switchMs(c.suit) * k_tube_in_end;
        for (double ms = 0.0; ms < leg_ms; ms += k_sample_ms) {
            TickPoint const now = atMs(ms);
            double const s = tubeIncomingProgress(c.state, now) / k_tube_in_end;
            if (s < k_tube_lift_hint_out_share || s >= k_tube_lift_hint_back_share) continue;
            std::optional<Vec3<double>> const b =
                bendOffset(humanArmPoses(c.state, aim, now, {}, c.presentation).right);
            ASSERT_TRUE(b.has_value()) << ms << " ms: the arm is straight";
            EXPECT_GT(b->x, 0.0) << ms << " ms";
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// The turn-back class (within one 0.25 ms sample of `k_tube_in_end`): the elbow bends more backward
// than outward, approaching the hand-over hint (`detail::keyElbowHint`, -chest.forward = -y).
TEST(TubeLiftElbowTest, JustBeforeTheHandOverTheRightElbowBendsMoreBackThanOut) {
    int checked = 0;
    for (Incoming const& c : incomingCases()) {
        SCOPED_TRACE(label(c.suit, c.slot, c.gun));
        WeaponAim const aim = forwardAim(c.state);
        double const leg_ms = switchMs(c.suit) * k_tube_in_end;
        for (double ms = leg_ms - k_sample_ms; ms < leg_ms; ms += k_sample_ms / 4.0) {
            TickPoint const now = atMs(ms);
            double const p = tubeIncomingProgress(c.state, now);
            if (p >= k_tube_in_end) continue;
            std::optional<Vec3<double>> const b =
                bendOffset(humanArmPoses(c.state, aim, now, {}, c.presentation).right);
            ASSERT_TRUE(b.has_value()) << ms << " ms: the arm is straight";
            EXPECT_GT(-b->y, b->x) << ms << " ms";
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// Continuity over the tube leg and 5 ms of the hand leg ("Continuous in `t`"): consecutive 0.25 ms
// samples move the right elbow at most 40 mm and the right wrist at most 10 mm.
TEST(TubeLiftElbowTest, TheRightArmMovesContinuouslyAcrossTheTubeLegAndTheHandOver) {
    int checked = 0;
    for (Incoming const& c : incomingCases()) {
        SCOPED_TRACE(label(c.suit, c.slot, c.gun));
        WeaponAim const aim = forwardAim(c.state);
        double const end_ms = (switchMs(c.suit) * k_tube_in_end) + 5.0;
        std::optional<HumanArmPose> last;
        for (double ms = 0.0; ms <= end_ms; ms += k_sample_ms) {
            HumanArmPose const r = humanArmPoses(c.state, aim, atMs(ms), {}, c.presentation).right;
            if (last) {
                EXPECT_LE(magnitude(r.elbow - last->elbow), k_max_elbow_step) << ms << " ms";
                EXPECT_LE(magnitude(r.wrist - last->wrist), k_max_wrist_step) << ms << " ms";
                ++checked;
            }
            last = r;
        }
    }
    EXPECT_GT(checked, 0);
}

}  // namespace
}  // namespace unbound
