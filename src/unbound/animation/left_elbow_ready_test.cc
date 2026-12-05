/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The left arm's ready share (human_arm_pose.hpp's detail::HoldTargets::left_ready_share,
// detail::solvedHoldArms, the eased support and steady of settledHoldArms, and the switch rules of
// humanArmPoses): a left arm leaving the ready pose keeps its elbow near the ready elbow. No
// interval, pitch or offset is pinned: pitches are read from the shipped table or swept.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/steady_hold.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr InventorySlot k_side_slot = InventorySlot::k_weapon_1;
constexpr InventorySlot k_small_slot = InventorySlot::k_weapon_2;
constexpr InventorySlot k_empty_slot = InventorySlot::k_weapon_4;
// The documented bound on the elbow of an arm solved toward the ready target with share 1.
constexpr MilliMeterF64 k_elbow_bound = 2.0 * mm;

void expectNear(Vec3<Length> const& want, Vec3<Length> const& got, Length tol) {
    EXPECT_QUANTITY_NEAR(want.x, got.x, tol);
    EXPECT_QUANTITY_NEAR(want.y, got.y, tol);
    EXPECT_QUANTITY_NEAR(want.z, got.z, tol);
}

void expectNear(Vec3<double> const& want, Vec3<double> const& got, double tol) {
    EXPECT_NEAR(want.x, got.x, tol);
    EXPECT_NEAR(want.y, got.y, tol);
    EXPECT_NEAR(want.z, got.z, tol);
}

void expectSameArm(HumanArmPose const& want, HumanArmPose const& got, Length tol = 1e-6 * mm) {
    EXPECT_EQ(want.hold, got.hold);
    EXPECT_EQ(want.grip, got.grip);
    expectNear(want.shoulder, got.shoulder, tol);
    expectNear(want.elbow, got.elbow, tol);
    expectNear(want.wrist, got.wrist, tol);
    expectNear(want.hand_forward, got.hand_forward, 1e-9);
    expectNear(want.hand_up, got.hand_up, 1e-9);
}

void expectExactArm(HumanArmPose const& want, HumanArmPose const& got) {
    EXPECT_EQ(want.hold, got.hold);
    EXPECT_EQ(want.grip, got.grip);
    for (auto const& [a, b] :
         {std::pair{want.shoulder, got.shoulder}, std::pair{want.elbow, got.elbow},
          std::pair{want.wrist, got.wrist}}) {
        EXPECT_EQ(a.x, b.x);
        EXPECT_EQ(a.y, b.y);
        EXPECT_EQ(a.z, b.z);
    }
    EXPECT_EQ(want.hand_forward.x, got.hand_forward.x);
    EXPECT_EQ(want.hand_forward.y, got.hand_forward.y);
    EXPECT_EQ(want.hand_forward.z, got.hand_forward.z);
    EXPECT_EQ(want.hand_up.x, got.hand_up.x);
    EXPECT_EQ(want.hand_up.y, got.hand_up.y);
    EXPECT_EQ(want.hand_up.z, got.hand_up.z);
}

// `suit` with its default side arm slot holding the pistol, its first small gun in weapon 2,
// `current` held, at view yaw 0 and `pitch_deg`.
PlayerState holding(suit::SuitType suit, InventorySlot current, double pitch_deg) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.spawn.loadout.weapons = game::defaultLoadout(suit).weapons;
    state.spawn.loadout.weapons.fill(weapon::WeaponType::k_none);
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_sword;
    state.spawn.loadout.weapons[static_cast<std::size_t>(k_side_slot)] =
        weapon::WeaponType::k_pistol;
    state.spawn.loadout.weapons[static_cast<std::size_t>(k_small_slot)] =
        game::defaultLoadout(suit).weapons[static_cast<std::size_t>(k_small_slot)];
    state.live.slots.current = static_cast<std::uint8_t>(current);
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
    return state;
}

weapon::WeaponType smallGun(suit::SuitType suit) {
    return game::defaultLoadout(suit).weapons[static_cast<std::size_t>(k_small_slot)];
}

WeaponAim aimOf(PlayerState const& state) {
    Vec3<double> const view = aimDirFromYawPitch(0.0, steadyViewPitchDeg(state) * k_deg);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

AgentPresentation settledPresentation(PlayerState const& state) {
    AgentPresentation p;
    p.previous_slot = state.live.slots.current;
    return p;
}

HumanArmPoses posed(PlayerState const& state, AgentPresentation const& presentation,
                    TickPoint now = k_now) {
    return humanArmPoses(state, aimOf(state), now, BodyMotion{}, presentation);
}

struct Switch {
    PlayerState state;
    AgentPresentation presentation;
};

// `suit` switched from `from` to `to` at `k_now`, view pitch `pitch_deg`.
Switch switched(suit::SuitType suit, InventorySlot from, InventorySlot to, double pitch_deg) {
    Switch s{holding(suit, to, pitch_deg), {}};
    s.state.live.slots.switched_at = k_now;
    s.presentation.previous_slot = static_cast<std::uint8_t>(from);
    return s;
}

TickPoint atMs(std::int64_t ms) { return k_now + ms * 1'000'000 * ns; }

// The torso, its chest and the ready left arm of `state` at its aim, no body motion.
struct Rig {
    PlayerState state;
    SkeletonPose torso;
    BoneFrame chest;
    HumanArmPose ready;
};

Rig rigOf(suit::SuitType suit) {
    Rig r;
    r.state = holding(suit, k_small_slot, 0.0);
    r.torso = torsoSkeletonPose(r.state, aimOf(r.state).frame, BodyMotion{});
    r.chest = r.torso.bones[toUnderlying(Bone::k_chest)];
    r.ready = detail::readyArmPose(r.torso, BodySide::k_left);
    return r;
}

// The ready target with its palm moved off it, so a hint changes the solved elbow.
detail::HandTarget offTarget(Rig const& r) {
    detail::HandTarget t = detail::readyHand(r.state.spawn.suit_type, r.ready);
    t.palm = t.palm + r.chest.forward * (80.0 * mm) + r.chest.right * (40.0 * mm);
    return t;
}

detail::HoldTargets leftTargets(detail::HandTarget const& left, HandHold hold, double share) {
    detail::HoldTargets t;
    t.left_hold = hold;
    t.left = left;
    t.left_ready_share = share;
    t.right_hold = HandHold::k_ready;
    return t;
}

Vec3<double> defaultHint(BoneFrame const& chest) { return -chest.right - chest.up; }

// --- detail::solvedHoldArms ---

TEST(LeftReadyShareSolveTest, AtShareZeroTheLeftArmIsTheUsualHintSolve) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        Rig const r = rigOf(suit);
        for (HandHold const hold : {HandHold::k_steady, HandHold::k_support}) {
            detail::HoldTargets const t = leftTargets(offTarget(r), hold, 0.0);
            HumanArmPose const want = detail::solvedArmPose(
                r.state, r.ready, t.left, defaultHint(r.chest), hold, r.chest.right);
            expectExactArm(want,
                           detail::solvedHoldArms(r.state, r.torso, t, {0.0, 0.0, 1.0}, 0.0).left);
        }
    }
}

TEST(LeftReadyShareSolveTest, AtShareOneTowardTheReadyTargetTheArmIsNearTheReadyPose) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        Rig const r = rigOf(suit);
        detail::HoldTargets const t =
            leftTargets(detail::readyHand(suit, r.ready), HandHold::k_steady, 1.0);
        HumanArmPose const left =
            detail::solvedHoldArms(r.state, r.torso, t, {0.0, 0.0, 1.0}, 0.0).left;
        expectNear(r.ready.wrist, left.wrist, 0.01 * mm);
        EXPECT_LE(magnitude(left.elbow - r.ready.elbow), k_elbow_bound);
        auto const& body = suitGeometry(suit).body_proportions;
        EXPECT_QUANTITY_NEAR(MilliMeterF64{body.upper_arm_length},
                             magnitude(left.elbow - left.shoulder), 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(MilliMeterF64{body.forearm_length}, magnitude(left.wrist - left.elbow),
                             1e-6 * mm);
    }
}

TEST(LeftReadyShareSolveTest, BetweenZeroAndOneTheHintIsTheDocumentedBlend) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        Rig const r = rigOf(suit);
        Vec3<double> const hu = normalized(defaultHint(r.chest));
        for (double const share : {0.25, 0.5, 0.8}) {
            SCOPED_TRACE("share " + std::to_string(share));
            detail::HoldTargets const t = leftTargets(offTarget(r), HandHold::k_steady, share);
            Vec3<double> const hint =
                detail::blendedHint(detail::readyElbowHint(r.ready, hu), hu, 1.0 - share);
            HumanArmPose const want = detail::solvedArmPose(r.state, r.ready, t.left, hint,
                                                            HandHold::k_steady, r.chest.right);
            expectSameArm(want,
                          detail::solvedHoldArms(r.state, r.torso, t, {0.0, 0.0, 1.0}, 0.0).left);
        }
    }
}

TEST(LeftReadyShareSolveTest, AShareAboveOneActsAsOne) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        Rig const r = rigOf(suit);
        HumanArmPose const one =
            detail::solvedHoldArms(r.state, r.torso,
                                   leftTargets(offTarget(r), HandHold::k_steady, 1.0),
                                   {0.0, 0.0, 1.0}, 0.0)
                .left;
        HumanArmPose const above =
            detail::solvedHoldArms(r.state, r.torso,
                                   leftTargets(offTarget(r), HandHold::k_steady, 2.5),
                                   {0.0, 0.0, 1.0}, 0.0)
                .left;
        expectExactArm(one, above);
    }
}

TEST(LeftReadyShareSolveTest, AtShareZeroASetLeftHintIsTheHint) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        Rig const r = rigOf(suit);
        detail::HoldTargets t = leftTargets(offTarget(r), HandHold::k_steady, 0.0);
        Vec3<double> const hint = normalized(r.chest.right * 0.3 - r.chest.forward);
        t.left_hint = hint;
        HumanArmPose const want = detail::solvedArmPose(r.state, r.ready, t.left, hint,
                                                        HandHold::k_steady, r.chest.right);
        expectExactArm(want,
                       detail::solvedHoldArms(r.state, r.torso, t, {0.0, 0.0, 1.0}, 0.0).left);
    }
}

TEST(LeftReadyShareSolveTest, AReloadHoldIgnoresTheShare) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        Rig const r = rigOf(suit);
        Vec3<double> const reload_hint = normalized(-r.chest.forward - r.chest.up);
        HumanArmPose const zero =
            detail::solvedHoldArms(r.state, r.torso,
                                   leftTargets(offTarget(r), HandHold::k_reload, 0.0), reload_hint,
                                   0.4)
                .left;
        for (double const share : {0.5, 1.0}) {
            expectExactArm(
                zero, detail::solvedHoldArms(r.state, r.torso,
                                             leftTargets(offTarget(r), HandHold::k_reload, share),
                                             reload_hint, 0.4)
                          .left);
        }
    }
}

// --- settledHoldArms: the eased support (pistol) and steady (default small gun) ---

// One settled sample: the arm, its targets and its weight `w` computed from the public pieces.
struct Settled {
    PlayerState state;
    HumanArmPose left;
    detail::HoldTargets targets;
    Rig rig;
    double w = 0.0;
};

Settled settledAt(suit::SuitType suit, InventorySlot slot, double pitch_deg) {
    Settled s;
    s.state = holding(suit, slot, pitch_deg);
    WeaponAim const aim = aimOf(s.state);
    weapon::WeaponType const gun = s.state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    WeaponBoxPose const held = firingWeaponPose(s.state, aim, slot);
    SteadyPitchInterval const row = steadyPitchInterval(suit, gun);
    s.left = settledHoldArms(s.state, aim, held, BodyMotion{}).left;
    s.rig.state = s.state;
    s.rig.torso = torsoSkeletonPose(s.state, aim.frame, BodyMotion{});
    s.rig.chest = s.rig.torso.bones[toUnderlying(Bone::k_chest)];
    s.rig.ready = detail::readyArmPose(s.rig.torso, BodySide::k_left);
    Vec3<Length> const pole = holdElbowPole(
        s.state, aim.frame, holdClassForSlot(suit, slot, s.state.spawn.loadout.weapons));
    s.targets = detail::settledHoldTargets(s.state, aim, held, s.rig.torso, row, pole);
    weapon::WeaponCategoryType const carrier = weapon::describe(gun).category;
    MilliMeterF64 const margin = carrier == weapon::WeaponCategoryType::k_side_arm
                                     ? supportMargin(suit, held, gun, s.rig.ready.shoulder)
                                     : steadyMargin(suit, held, gun, carrier, s.rig.ready.shoulder);
    s.w = std::min(steadyWeight(margin), steadyPitchWeight(row, steadyViewPitchDeg(s.state)));
    return s;
}

// The left arm solved toward the settled left target with the default hint.
HumanArmPose defaultSolve(Settled const& s) {
    return detail::solvedArmPose(s.state, s.rig.ready, s.targets.left,
                                 detail::defaultElbowHint(s.rig.chest, BodySide::k_left),
                                 s.targets.left_hold, s.rig.chest.right);
}

constexpr std::array<InventorySlot, 2> k_eased_slots = {k_side_slot, k_small_slot};

weapon::WeaponType gunIn(suit::SuitType suit, InventorySlot slot) {
    return slot == k_side_slot ? weapon::WeaponType::k_pistol : smallGun(suit);
}

TEST(LeftReadyShareSettledTest, AtEachIntervalEndTheElbowDoesNotJump) {
    int ends = 0;
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const slot : k_eased_slots) {
            SteadyPitchInterval const row = steadyPitchInterval(suit, gunIn(suit, slot));
            if (row.min_deg > row.max_deg) continue;
            for (auto const [end, inward] :
                 {std::pair<double, double>{row.min_deg, 0.1}, {row.max_deg, -0.1}}) {
                if (end <= -89.0 || end >= 89.0) continue;
                SCOPED_TRACE(std::string(suit::name(suit)) + " slot " +
                             std::to_string(toUnderlying(slot)) + " end " + std::to_string(end));
                ++ends;
                HumanArmPose const at = settledAt(suit, slot, end).left;
                HumanArmPose const in = settledAt(suit, slot, end + inward).left;
                EXPECT_LE(magnitude(at.elbow - in.elbow), k_elbow_bound);
            }
        }
    }
    EXPECT_GT(ends, 0);
}

TEST(LeftReadyShareSettledTest, TheTargetsCarryTheShareOfTheWeight) {
    int seen = 0;
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const slot : k_eased_slots) {
            SteadyPitchInterval const row = steadyPitchInterval(suit, gunIn(suit, slot));
            if (row.min_deg > row.max_deg) continue;
            for (double p = std::max<double>(row.min_deg, -89.0);
                 p <= std::min<double>(row.max_deg, 89.0); p += 0.25) {
                Settled const s = settledAt(suit, slot, p);
                if (s.w <= 0.0 || s.w >= 1.0) continue;
                SCOPED_TRACE(std::string(suit::name(suit)) + " pitch " + std::to_string(p) + " w " +
                             std::to_string(s.w));
                ++seen;
                EXPECT_NEAR(std::max(0.0, 1.0 - 2.0 * s.w), s.targets.left_ready_share, 1e-9);
            }
        }
    }
    EXPECT_GT(seen, 0);
}

TEST(LeftReadyShareSettledTest, BelowHalfWeightTheElbowLiesOnTheReadySide) {
    int seen = 0;
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const slot : k_eased_slots) {
            SteadyPitchInterval const row = steadyPitchInterval(suit, gunIn(suit, slot));
            if (row.min_deg > row.max_deg) continue;
            for (double p = std::max<double>(row.min_deg, -89.0);
                 p <= std::min<double>(row.max_deg, 89.0); p += 0.25) {
                Settled const s = settledAt(suit, slot, p);
                if (s.w <= 0.0 || s.w >= 0.5) continue;
                SCOPED_TRACE(std::string(suit::name(suit)) + " pitch " + std::to_string(p) + " w " +
                             std::to_string(s.w));
                ++seen;
                Length const settled_off = magnitude(s.left.elbow - s.rig.ready.elbow);
                Length const default_off = magnitude(defaultSolve(s).elbow - s.rig.ready.elbow);
                EXPECT_LT(settled_off, default_off);
            }
        }
    }
    EXPECT_GT(seen, 0);
}

TEST(LeftReadyShareSettledTest, FromHalfWeightTheLeftArmIsTheDefaultHintSolve) {
    int seen = 0;
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const slot : k_eased_slots) {
            SteadyPitchInterval const row = steadyPitchInterval(suit, gunIn(suit, slot));
            if (row.min_deg > row.max_deg) continue;
            for (double p = std::max<double>(row.min_deg, -89.0);
                 p <= std::min<double>(row.max_deg, 89.0); p += 0.25) {
                Settled const s = settledAt(suit, slot, p);
                if (s.w < 0.5 || s.w >= 1.0) continue;
                SCOPED_TRACE(std::string(suit::name(suit)) + " pitch " + std::to_string(p) + " w " +
                             std::to_string(s.w));
                ++seen;
                expectSameArm(defaultSolve(s), s.left);
            }
        }
    }
    EXPECT_GT(seen, 0);
}

// --- humanArmPoses: switches leaving the ready pose ---

// The pitch below the pistol's support row and its release band; nullopt below -89 degrees.
std::optional<double> belowPistolRow(suit::SuitType suit) {
    SteadyPitchInterval const row = steadyPitchInterval(suit, weapon::WeaponType::k_pistol);
    if (row.min_deg > row.max_deg) return 0.0;
    double const pitch = static_cast<double>(row.min_deg) - k_steady_release_pitch_band - 1.0;
    if (pitch < -89.0) return std::nullopt;
    return pitch;
}

void expectFirstTickKeepsTheArm(suit::SuitType suit, InventorySlot from, double pitch) {
    PlayerState const before_state = holding(suit, from, pitch);
    HumanArmPose const before = posed(before_state, settledPresentation(before_state)).left;
    Switch const s = switched(suit, from, k_small_slot, pitch);
    HumanArmPose const first = posed(s.state, s.presentation, k_now).left;
    EXPECT_LE(magnitude(first.elbow - before.elbow), k_elbow_bound);
    EXPECT_LE(magnitude(first.wrist - before.wrist), 0.01 * mm);
}

// The largest 1 ms left elbow step of the switch, sampled until both progresses reach 1, and the
// first tick's step from the settled outgoing arm.
struct Steps {
    Length largest = 0.0 * mm;
    Length first = 0.0 * mm;
    bool ended = false;
};

Steps elbowSteps(suit::SuitType suit, InventorySlot from, double pitch) {
    PlayerState const before_state = holding(suit, from, pitch);
    Vec3<Length> last = posed(before_state, settledPresentation(before_state)).left.elbow;
    Switch const s = switched(suit, from, k_small_slot, pitch);
    Steps out;
    for (std::int64_t ms = 0; ms < 10'000; ++ms) {
        TickPoint const now = atMs(ms);
        Vec3<Length> const elbow = posed(s.state, s.presentation, now).left.elbow;
        Length const step = magnitude(elbow - last);
        if (ms == 0) out.first = step;
        out.largest = std::max(out.largest, step);
        last = elbow;
        if (slotSwitchProgress(s.state, now) >= 1.0 && tubeOutgoingProgress(s.state, now) >= 1.0) {
            out.ended = true;
            break;
        }
    }
    return out;
}

TEST(LeftReadyShareSwitchTest, FromAReadyPistolTheFirstTickKeepsTheLeftArm) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        std::optional<double> const pitch = belowPistolRow(suit);
        if (!pitch.has_value()) continue;
        expectFirstTickKeepsTheArm(suit, k_side_slot, *pitch);
    }
}

TEST(LeftReadyShareSwitchTest, FromAnEmptySlotTheFirstTickKeepsTheLeftArm) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        expectFirstTickKeepsTheArm(suit, k_empty_slot, 0.0);
    }
}

TEST(LeftReadyShareSwitchTest, NoMillisecondStepsTheLeftElbowFar) {
    for (suit::SuitType const suit : k_suits) {
        std::optional<double> const pitch = belowPistolRow(suit);
        for (auto const [from, p] :
             {std::pair{k_side_slot, pitch}, std::pair{k_empty_slot, std::optional{0.0}}}) {
            if (!p.has_value()) continue;
            SCOPED_TRACE(std::string(suit::name(suit)) + " from " +
                         std::to_string(toUnderlying(from)));
            Steps const st = elbowSteps(suit, from, *p);
            EXPECT_TRUE(st.ended);
            EXPECT_LE(st.largest, 10.0 * mm);
        }
    }
}

// --- smoke ---

TEST(LeftReadyShareSmokeTest, AHeavyLeavesItsReadyPistolForItsSmallGunWithoutAnElbowJump) {
    std::optional<double> const pitch = belowPistolRow(suit::SuitType::k_heavy);
    if (!pitch.has_value()) GTEST_SKIP() << "the pistol's row reaches the lowest view pitch";
    PlayerState const settled = holding(suit::SuitType::k_heavy, k_side_slot, *pitch);
    ASSERT_EQ(posed(settled, settledPresentation(settled)).left.hold, HandHold::k_ready);
    Steps const st = elbowSteps(suit::SuitType::k_heavy, k_side_slot, *pitch);
    ASSERT_TRUE(st.ended);
    EXPECT_LE(st.first, k_elbow_bound);
    EXPECT_LE(st.largest, 10.0 * mm);
}

}  // namespace
}  // namespace unbound
