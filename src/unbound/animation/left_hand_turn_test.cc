/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// humanArmPoses' left hand turning onto and off the steady (animation/human_arm_pose.hpp, the
// `turn` rule): an even turn on the draw's and the put-away's legs, a put-away that starts from the
// settled hold, the back of the hand passing outward on the draw and inward onto the attach, no
// flip across the view pitch, and the light suit's disc launcher S drawn and put away end to end.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};
constexpr std::array k_slots{StowSlot::k_small, StowSlot::k_medium};
constexpr std::array k_leg_pitches_deg{0.0, -45.0, -80.0};
// The evenness bound: no 1 ms step of a leg over this many times the leg's mean step.
constexpr double k_even_ratio = 3.0;
// The put-away's leg onto the attach turns the hand from the stow direction to the gun's rear, a
// longer swing near the pole of the heavy suit's steepest view pitch; its largest step reaches
// about 3.06 times the mean, so that leg alone has this wider bound.
constexpr double k_onto_attach_even_ratio = 3.25;

WeaponAim aimAt(PlayerState const& state, double pitch_deg) {
    // The layout state faces +y.
    Vec3<double> const view = aimDirFromYawPitch(std::numbers::pi / 2.0, pitch_deg * k_deg);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

struct Case {
    suit::SuitType suit;
    StowSlot slot;
    weapon::WeaponType gun;
    TubeLayoutState layout;
};

std::vector<Case> cases() {
    std::vector<Case> out;
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                std::optional<TubeLayoutState> const l = tubeLayoutState(suit, slot, gun);
                if (l.has_value()) out.push_back(Case{suit, slot, gun, *l});
            }
        }
    }
    return out;
}

std::string label(Case const& c, double pitch) {
    return std::string(suit::name(c.suit)) + " slot " + std::to_string(static_cast<int>(c.slot)) +
           " gun " + std::to_string(static_cast<int>(c.gun)) + " pitch " + std::to_string(pitch);
}

struct Switching {
    PlayerState state;
    AgentPresentation presentation;
};

// The gun held, no switch.
Switching held(TubeLayoutState const& layout) {
    Switching s{layout.state, {}};
    s.state.live.slots.current = static_cast<std::uint8_t>(layout.slot);
    return s;
}

// The gun drawn from the melee slot, the switch stamped at `k_now`.
Switching incomingSwitch(TubeLayoutState const& layout) {
    Switching s = held(layout);
    s.state.live.slots.switched_at = k_now;
    s.presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
    return s;
}

// The gun put away to the melee slot, the switch stamped at `k_now`.
Switching outgoingSwitch(TubeLayoutState const& layout) {
    Switching s{layout.state, {}};
    s.state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    s.state.live.slots.switched_at = k_now;
    s.presentation.previous_slot = static_cast<std::uint8_t>(layout.slot);
    return s;
}

TickPoint atMs(std::int64_t ms) { return k_now + ms * 1'000'000 * ns; }

HumanArmPose leftAt(Switching const& s, WeaponAim const& aim, TickPoint now) {
    return humanArmPoses(s.state, aim, now, bodyMotionTarget(s.state, aim, s.presentation),
                         s.presentation)
        .left;
}

// The angle of the rotation between the hand frames (forward, up, forward x up) of `a` and `b`.
double handTurn(HumanArmPose const& a, HumanArmPose const& b) {
    double const trace = dot(a.hand_forward, b.hand_forward) + dot(a.hand_up, b.hand_up) +
                         dot(cross(a.hand_forward, a.hand_up), cross(b.hand_forward, b.hand_up));
    return std::acos(std::clamp((trace - 1.0) / 2.0, -1.0, 1.0));
}

Vec3<Length> palmOf(suit::SuitType suit, HumanArmPose const& arm) {
    return arm.wrist + arm.hand_forward * MilliMeterF64{suitHand(suit).wrist_to_palm};
}

// The left hand at every 1 ms tick whose `progress` lies in [from, to).
template <typename Progress>
std::vector<HumanArmPose> leg(Switching const& s, WeaponAim const& aim, Progress progress,
                              double from, double to) {
    std::vector<HumanArmPose> out;
    for (std::int64_t ms = 0;; ++ms) {
        double const p = progress(s.state, atMs(ms));
        if (p >= to) break;
        if (p >= from) out.push_back(leftAt(s, aim, atMs(ms)));
    }
    return out;
}

// Each 1 ms turn of the leg at most `ratio` times the leg's mean 1 ms turn.
void expectEven(std::vector<HumanArmPose> const& samples, std::string const& what,
                double ratio = k_even_ratio) {
    ASSERT_GE(samples.size(), 3U) << what;
    double largest = 0.0;
    double sum = 0.0;
    for (std::size_t i = 1; i < samples.size(); ++i) {
        double const step = handTurn(samples[i - 1], samples[i]);
        largest = std::max(largest, step);
        sum += step;
    }
    double const mean = sum / static_cast<double>(samples.size() - 1);
    EXPECT_LE(largest, ratio * mean + 1e-9)
        << what << ": largest 1 ms turn " << largest / k_deg << " deg, mean " << mean / k_deg;
}

double drawProgress(PlayerState const& state, TickPoint now) {
    return slotSwitchProgress(state, now);
}
double putAwayProgress(PlayerState const& state, TickPoint now) {
    return tubeOutgoingProgress(state, now);
}

void expectSameHand(suit::SuitType suit, HumanArmPose const& want, HumanArmPose const& got,
                    std::string const& what) {
    EXPECT_LE(handTurn(want, got), 0.5 * k_deg) << what;
    EXPECT_LE(magnitude(palmOf(suit, want) - palmOf(suit, got)), 1.0 * mm) << what;
}

TEST(LeftHandTurnTest, TheDrawsLegTurnsTheLeftHandEvenly) {
    for (Case const& c : cases()) {
        for (double const pitch : k_leg_pitches_deg) {
            Switching const s = incomingSwitch(c.layout);
            WeaponAim const aim = aimAt(s.state, pitch);
            expectEven(leg(s, aim, drawProgress, k_tube_in_end, 1.0), "draw " + label(c, pitch));
        }
    }
}

TEST(LeftHandTurnTest, ThePutAwaysLegsTurnTheLeftHandEvenly) {
    for (Case const& c : cases()) {
        for (double const pitch : k_leg_pitches_deg) {
            Switching const s = outgoingSwitch(c.layout);
            WeaponAim const aim = aimAt(s.state, pitch);
            expectEven(leg(s, aim, putAwayProgress, 0.0, k_take_over_end),
                       "put-away onto the attach " + label(c, pitch), k_onto_attach_even_ratio);
            expectEven(leg(s, aim, putAwayProgress, k_hand_back_end, 1.0),
                       "put-away back " + label(c, pitch));
        }
    }
}

TEST(LeftHandTurnTest, ThePutAwayStartsFromTheSettledHold) {
    for (Case const& c : cases()) {
        for (double const pitch : k_leg_pitches_deg) {
            Switching const before = held(c.layout);
            Switching const s = outgoingSwitch(c.layout);
            WeaponAim const aim = aimAt(s.state, pitch);
            expectSameHand(c.suit, leftAt(before, aim, k_now), leftAt(s, aim, k_now),
                           label(c, pitch));
        }
    }
}

// The chest's right of the switch's torso.
Vec3<double> chestRight(Switching const& s, WeaponAim const& aim) {
    return torsoSkeletonPose(s.state, aim.frame, bodyMotionTarget(s.state, aim, s.presentation))
        .bones[toUnderlying(Bone::k_chest)]
        .right;
}

TEST(LeftHandTurnTest, AtLevelTheBackOfTheDrawsHandFacesOutwardAndThePutAwaysInward) {
    int steadied = 0;
    for (Case const& c : cases()) {
        Switching const settled = held(c.layout);
        WeaponAim const aim = aimAt(settled.state, 0.0);
        if (leftAt(settled, aim, k_now).hold != HandHold::k_steady) continue;
        ++steadied;

        Switching const in = incomingSwitch(c.layout);
        // Midpoint of the draw's leg [1/3, 1).
        TickPoint const mid_in =
            k_now + toNanos(suit::describe(c.suit).slot_switch_duration) * 2 / 3 * ns;
        ASSERT_NEAR(slotSwitchProgress(in.state, mid_in), 2.0 / 3.0, 1e-9);
        EXPECT_GT(dot(leftAt(in, aim, mid_in).hand_up, chestRight(in, aim) * -1.0), 0.0)
            << "draw " << label(c, 0.0);

        Switching const out = outgoingSwitch(c.layout);
        TickPoint const mid_out =
            k_now + toNanos(suit::describe(c.suit).slot_switch_duration) / 15 * ns;
        ASSERT_NEAR(tubeOutgoingProgress(out.state, mid_out), k_take_over_end / 2.0, 1e-9);
        EXPECT_LT(dot(leftAt(out, aim, mid_out).hand_up, chestRight(out, aim) * -1.0), 0.0)
            << "put-away " << label(c, 0.0);
    }
    EXPECT_GT(steadied, 0);
}

// Promised for the light and medium suits at level aim only.
TEST(LeftHandTurnTest, ALightOrMediumPutAwayAtLevelTurnsTheBackOfTheHandInward) {
    int checked = 0;
    for (Case const& c : cases()) {
        if (c.suit == suit::SuitType::k_heavy) continue;
        ++checked;
        Switching const out = outgoingSwitch(c.layout);
        WeaponAim const aim = aimAt(out.state, 0.0);
        TickPoint const mid_out =
            k_now + toNanos(suit::describe(c.suit).slot_switch_duration) / 15 * ns;
        ASSERT_NEAR(tubeOutgoingProgress(out.state, mid_out), k_take_over_end / 2.0, 1e-9);
        EXPECT_GT(dot(leftAt(out, aim, mid_out).hand_up, chestRight(out, aim)), 0.0)
            << label(c, 0.0);
    }
    EXPECT_GT(checked, 0);
}

TEST(LeftHandTurnTest, SweepingTheViewPitchNeverFlipsTheHeldGunsLeftHand) {
    for (Case const& c : cases()) {
        Switching const s = held(c.layout);
        std::optional<HumanArmPose> prev;
        double worst = 0.0;
        double worst_at = 0.0;
        for (int i = 0; i <= (60 + 89) * 4; ++i) {
            double const pitch = -89.0 + 0.25 * i;
            HumanArmPose const left = leftAt(s, aimAt(s.state, pitch), k_now);
            if (prev.has_value()) {
                double const step = handTurn(*prev, left);
                if (step > worst) {
                    worst = step;
                    worst_at = pitch;
                }
            }
            prev = left;
        }
        EXPECT_LE(worst, 30.0 * k_deg)
            << label(c, worst_at) << ": a 0.25 degree step to here turns " << worst / k_deg
            << " degrees";
    }
}

TEST(LeftHandTurnSmokeTest, ALightDrawsAndPutsAwayTheDiscLauncherSWithAnEvenTurn) {
    std::optional<TubeLayoutState> const layout = tubeLayoutState(
        suit::SuitType::k_light, StowSlot::k_small, weapon::WeaponType::k_disc_launcher_s);
    ASSERT_TRUE(layout.has_value());
    std::int64_t const d_ns = toNanos(suit::describe(suit::SuitType::k_light).slot_switch_duration);

    Switching const in = incomingSwitch(*layout);
    WeaponAim const aim = aimAt(in.state, 0.0);
    TickPoint const drawn = k_now + d_ns * ns;
    ASSERT_EQ(slotSwitchProgress(in.state, drawn), 1.0);
    EXPECT_EQ(leftAt(in, aim, drawn).hold, HandHold::k_steady);
    expectEven(leg(in, aim, drawProgress, k_tube_in_end, 1.0), "draw");

    Switching const settled = held(*layout);
    Switching const out = outgoingSwitch(*layout);
    expectSameHand(suit::SuitType::k_light, leftAt(settled, aim, k_now), leftAt(out, aim, k_now),
                   "put-away start");
    expectEven(leg(out, aim, putAwayProgress, 0.0, k_take_over_end), "put-away onto the attach",
               k_onto_attach_even_ratio);
    expectEven(leg(out, aim, putAwayProgress, k_hand_back_end, 1.0), "put-away back");
    TickPoint const away = k_now + d_ns * ns;
    ASSERT_EQ(tubeOutgoingProgress(out.state, away), 1.0);
    EXPECT_EQ(leftAt(out, aim, away).hold, HandHold::k_ready);
}

}  // namespace
}  // namespace unbound
