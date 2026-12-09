/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The arms around a tube switch: the left hand on the outgoing gun's front attach
// (`detail::frontAttachTarget`, `humanArmPoses`' outgoing rule) and the utility arm's lift
// (`armPose`'s idle blend toward `ArmKeyframe::k_switch_lift` by `tubeLiftWeight`, and the phases
// that skip it).
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};
constexpr std::array k_slots{StowSlot::k_small, StowSlot::k_medium};
constexpr std::array k_pitches_deg{-60.0, 0.0, 60.0};
constexpr Length k_tol = 1e-6 * mm;
constexpr Length k_on_point = 1.0 * mm;  // criterion 3

WeaponAim aimAt(PlayerState const& state, double pitch_deg) {
    // The layout state faces +y.
    Vec3<double> const view =
        aimDirFromYawPitch(std::numbers::pi / 2.0, pitch_deg * std::numbers::pi / 180.0);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

void expectNear(Vec3<Length> const& want, Vec3<Length> const& got, Length tol) {
    EXPECT_QUANTITY_NEAR(want.x, got.x, tol);
    EXPECT_QUANTITY_NEAR(want.y, got.y, tol);
    EXPECT_QUANTITY_NEAR(want.z, got.z, tol);
}

void expectNearDir(Vec3<double> const& want, Vec3<double> const& got, double tol) {
    EXPECT_NEAR(want.x, got.x, tol);
    EXPECT_NEAR(want.y, got.y, tol);
    EXPECT_NEAR(want.z, got.z, tol);
}

std::vector<TubeLayoutState> layouts(suit::SuitType suit) {
    std::vector<TubeLayoutState> out;
    for (StowSlot const slot : k_slots) {
        for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
            std::optional<TubeLayoutState> const l = tubeLayoutState(suit, slot, gun);
            if (l.has_value()) out.push_back(*l);
        }
    }
    return out;
}

weapon::WeaponType gunOf(TubeLayoutState const& layout) {
    return layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
}

struct Switching {
    PlayerState state;
    AgentPresentation presentation;
};

// `layout`'s gun put away to the melee slot (outgoing) or drawn from it (incoming) at `k_now`.
Switching switching(TubeLayoutState const& layout, bool incoming) {
    Switching s{layout.state, {}};
    auto const gun_slot = static_cast<std::uint8_t>(layout.slot);
    auto const melee = static_cast<std::uint8_t>(InventorySlot::k_melee);
    s.state.live.slots.current = incoming ? gun_slot : melee;
    s.state.live.slots.switched_at = k_now;
    s.presentation.previous_slot = incoming ? melee : gun_slot;
    return s;
}

std::int64_t switchNs(suit::SuitType suit) {
    return toNanos(suit::describe(suit).slot_switch_duration);
}

TickPoint atShare(suit::SuitType suit, double p) {
    return k_now + static_cast<std::int64_t>(std::llround(p * switchNs(suit))) * ns;
}

// A box with orthonormal axes rotated from the world axes by `yaw` about z then `roll` about the
// box's forward, centred at `center`.
WeaponBoxPose boxAt(Vec3<Length> const& center, double yaw, double roll) {
    Vec3<double> const forward{std::cos(yaw), std::sin(yaw), 0.0};
    Vec3<double> const flat_right{std::sin(yaw), -std::cos(yaw), 0.0};
    Vec3<double> const z{0.0, 0.0, 1.0};
    Vec3<double> const right = flat_right * std::cos(roll) + z * std::sin(roll);
    Vec3<double> const up = cross(right, forward);
    return WeaponBoxPose{.center = center,
                         .forward = forward,
                         .right = right,
                         .up = up,
                         .half_extents = Vec3<Length>{30.0 * mm, 40.0 * mm, 200.0 * mm}};
}

// The point `p` in `box`'s frame (right, up, forward) mm.
Vec3<double> inFrame(WeaponBoxPose const& box, Vec3<Length> const& p) {
    Vec3<Length> const d = p - box.center;
    return Vec3<double>{dot(d, box.right).numerical_value_in(mm),
                        dot(d, box.up).numerical_value_in(mm),
                        dot(d, box.forward).numerical_value_in(mm)};
}

// --- detail::frontAttachTarget ---

TEST(FrontAttachTargetTest, IsThePalmDownOnTheFrontAttachAFistTowardTheBoxRear) {
    for (suit::SuitType const suit : k_suits) {
        for (TubeLayoutState const& layout : layouts(suit)) {
            weapon::WeaponType const gun = gunOf(layout);
            SCOPED_TRACE(std::string(suit::name(suit)) + " gun " +
                         std::to_string(static_cast<int>(gun)));
            WeaponBoxPose const box =
                boxAt(Vec3<Length>{100.0 * mm, -50.0 * mm, 1200.0 * mm}, 0.7, 0.4);
            detail::HandTarget const t = detail::frontAttachTarget(box, gun, suit);
            expectNear(tubeAttachPoint(box, gun, TubeSide::k_left) +
                           box.up * MilliMeterF64{suitHand(suit).palm_half.up},
                       t.palm, k_tol);
            expectNearDir(box.forward * -1.0, t.forward, 1e-12);
            expectNearDir(box.up, t.up, 1e-12);
            EXPECT_EQ(t.grip, HandGrip::k_fist);
        }
    }
}

TEST(FrontAttachTargetTest, PointsTheFingersTowardTheBoxRearAtEveryOrientation) {
    // Barrel left (forward -x), barrel up (forward +z) and an oblique box.
    Vec3<Length> const c{100.0 * mm, -50.0 * mm, 1200.0 * mm};
    WeaponBoxPose barrel_up = boxAt(c, 0.0, 0.0);
    barrel_up.forward = Vec3<double>{0.0, 0.0, 1.0};
    barrel_up.right = Vec3<double>{0.0, -1.0, 0.0};
    barrel_up.up = cross(barrel_up.right, barrel_up.forward);
    std::array const boxes{boxAt(c, std::numbers::pi, 0.0), barrel_up, boxAt(c, -2.3, 1.1)};
    for (suit::SuitType const suit : k_suits) {
        for (TubeLayoutState const& layout : layouts(suit)) {
            weapon::WeaponType const gun = gunOf(layout);
            for (std::size_t i = 0; i < boxes.size(); ++i) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " gun " +
                             std::to_string(static_cast<int>(gun)) + " box " + std::to_string(i));
                WeaponBoxPose const& box = boxes[i];
                detail::HandTarget const t = detail::frontAttachTarget(box, gun, suit);
                expectNear(tubeAttachPoint(box, gun, TubeSide::k_left) +
                               box.up * MilliMeterF64{suitHand(suit).palm_half.up},
                           t.palm, k_tol);
                expectNearDir(box.forward * -1.0, t.forward, 1e-12);
                expectNearDir(box.up, t.up, 1e-12);
                EXPECT_EQ(t.grip, HandGrip::k_fist);
            }
        }
    }
}

TEST(FrontAttachTargetTest, TheHandFrameRotatesWithTheBox) {
    auto const local = [](WeaponBoxPose const& box, Vec3<double> const& d) {
        return Vec3<double>{dot(d, box.right), dot(d, box.up), dot(d, box.forward)};
    };
    for (suit::SuitType const suit : k_suits) {
        for (TubeLayoutState const& layout : layouts(suit)) {
            weapon::WeaponType const gun = gunOf(layout);
            WeaponBoxPose const a = boxAt(Vec3<Length>{0.0 * mm, 0.0 * mm, 1000.0 * mm}, 0.0, 0.0);
            WeaponBoxPose const b =
                boxAt(Vec3<Length>{250.0 * mm, 400.0 * mm, 1300.0 * mm}, 2.1, -0.8);
            detail::HandTarget const ta = detail::frontAttachTarget(a, gun, suit);
            detail::HandTarget const tb = detail::frontAttachTarget(b, gun, suit);
            expectNearDir(local(a, ta.forward), local(b, tb.forward), 1e-9);
            expectNearDir(local(a, ta.up), local(b, tb.up), 1e-9);
        }
    }
}

TEST(FrontAttachTargetTest, MovesRigidlyWithTheBox) {
    for (suit::SuitType const suit : k_suits) {
        for (TubeLayoutState const& layout : layouts(suit)) {
            weapon::WeaponType const gun = gunOf(layout);
            WeaponBoxPose const a = boxAt(Vec3<Length>{0.0 * mm, 0.0 * mm, 1000.0 * mm}, 0.0, 0.0);
            WeaponBoxPose const b =
                boxAt(Vec3<Length>{250.0 * mm, 400.0 * mm, 1300.0 * mm}, 2.1, -0.8);
            Vec3<double> const in_a = inFrame(a, detail::frontAttachTarget(a, gun, suit).palm);
            Vec3<double> const in_b = inFrame(b, detail::frontAttachTarget(b, gun, suit).palm);
            expectNearDir(in_a, in_b, 1e-6);
        }
    }
}

// --- humanArmPoses: the left hand on the outgoing gun (criterion 3, left-hand half) ---

// Over [k_take_over_end, k_hand_back_end) the left target is F(O) itself, so wherever its wrist
// point is within reach the palm centre is on it, the hand along the gun and its back up.
TEST(HumanArmPosesTubeTest, TheLeftHandHoldsTheOutgoingGunsFrontAttachOverItsLeg) {
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& body = suitGeometry(suit).body_proportions;
        Length const reach = MilliMeterF64{body.upper_arm_length + body.forearm_length};
        Length const to_palm = detail::wristToPalm(suit);
        for (TubeLayoutState const& layout : layouts(suit)) {
            weapon::WeaponType const gun = gunOf(layout);
            Switching const s = switching(layout, false);
            for (double const pitch : k_pitches_deg) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " gun " +
                             std::to_string(static_cast<int>(gun)) + " pitch " +
                             std::to_string(pitch));
                WeaponAim const aim = aimAt(s.state, pitch);
                int on = 0;
                int samples = 0;
                for (int i = 0; i <= 20; ++i) {
                    double const p =
                        k_take_over_end + (k_hand_back_end - k_take_over_end) * (i / 21.0);
                    TickPoint const now = atShare(suit, p);
                    double const t_out = tubeOutgoingProgress(s.state, now);
                    if (t_out < k_take_over_end || t_out >= k_hand_back_end) continue;
                    ++samples;
                    std::optional<SwitchGunPose> const out =
                        tubeSwitchPoses(s.state, aim, now, {}, s.presentation).outgoing;
                    ASSERT_TRUE(out.has_value()) << p;
                    EXPECT_EQ(out->holder, Holder::k_left_hand) << p;
                    detail::HandTarget const f = detail::frontAttachTarget(out->box, gun, suit);
                    HumanArmPose const left =
                        humanArmPoses(s.state, aim, now, {}, s.presentation).left;
                    EXPECT_EQ(left.hold, HandHold::k_grip) << p;
                    if (magnitude(f.palm - f.forward * to_palm - left.shoulder) > reach) continue;
                    ++on;
                    expectNear(f.palm, palmCenter(suit, left), k_on_point);
                    expectNearDir(f.forward, left.hand_forward, 1e-6);
                }
                EXPECT_GT(samples, 0);
                std::string const where = std::string(suit::name(suit)) + "_gun" +
                                          std::to_string(static_cast<int>(gun)) + "_pitch" +
                                          std::to_string(static_cast<int>(pitch));
                RecordProperty("left_out_of_reach_" + where, samples - on);
                std::printf("[measured] %s left hand out of reach %d of %d samples\n",
                            where.c_str(), samples - on, samples);
                // The tube table keeps the left target in reach at the take-over and hand-back
                // keys (`TubePathMeasure::left_reach_mm`), so the leg's first sample is on it.
                EXPECT_GT(on, 0);
            }
        }
    }
}

// On the left-hand leg, wherever the palm is on its target, the fingers point toward the outgoing
// gun's rear.
TEST(HumanArmPosesTubeTest, OnTheLeftHandLegTheFingersPointTowardTheOutgoingGunsRear) {
    for (suit::SuitType const suit : k_suits) {
        for (TubeLayoutState const& layout : layouts(suit)) {
            weapon::WeaponType const gun = gunOf(layout);
            Switching const s = switching(layout, false);
            for (double const pitch : k_pitches_deg) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " gun " +
                             std::to_string(static_cast<int>(gun)) + " pitch " +
                             std::to_string(pitch));
                WeaponAim const aim = aimAt(s.state, pitch);
                int on = 0;
                for (int i = 0; i <= 20; ++i) {
                    double const p =
                        k_take_over_end + (k_hand_back_end - k_take_over_end) * (i / 21.0);
                    TickPoint const now = atShare(suit, p);
                    double const t_out = tubeOutgoingProgress(s.state, now);
                    if (t_out < k_take_over_end || t_out >= k_hand_back_end) continue;
                    std::optional<SwitchGunPose> const out =
                        tubeSwitchPoses(s.state, aim, now, {}, s.presentation).outgoing;
                    ASSERT_TRUE(out.has_value()) << p;
                    detail::HandTarget const f = detail::frontAttachTarget(out->box, gun, suit);
                    HumanArmPose const left =
                        humanArmPoses(s.state, aim, now, {}, s.presentation).left;
                    if (magnitude(palmCenter(suit, left) - f.palm) > k_on_point) continue;
                    ++on;
                    EXPECT_LT(dot(left.hand_forward, out->box.forward), 0.0) << p;
                }
                EXPECT_GT(on, 0);
            }
        }
    }
}

// The hand reaches the front attach at the take-over and leaves it after the hand-back: the left
// palm is continuous across both keys.
TEST(HumanArmPosesTubeTest, TheLeftHandIsContinuousAcrossTheTakeOverAndTheHandBack) {
    for (suit::SuitType const suit : k_suits) {
        for (TubeLayoutState const& layout : layouts(suit)) {
            Switching const s = switching(layout, false);
            WeaponAim const aim = aimAt(s.state, 0.0);
            for (double const key : {k_take_over_end, k_hand_back_end}) {
                TickPoint const t = atShare(suit, key);
                Vec3<Length> const before = palmCenter(
                    suit, humanArmPoses(s.state, aim, t - 1000 * ns, {}, s.presentation).left);
                Vec3<Length> const after = palmCenter(
                    suit, humanArmPoses(s.state, aim, t + 1000 * ns, {}, s.presentation).left);
                EXPECT_LE(magnitude(after - before), 1.0 * mm) << suit::name(suit) << " at " << key;
            }
        }
    }
}

// --- armPose: the utility arm's lift (criterion 7) ---

std::array<Vec3<Length>, 4> keyframeJoints(PlayerState const& state, WeaponAim const& aim,
                                           Vec3<Length> const& root, ArmKeyframe key) {
    suit::SuitType const suit = state.spawn.suit_type;
    BoneFrame const chest =
        torsoSkeletonPose(state, aim.frame, {}).bones[toUnderlying(Bone::k_chest)];
    return armForward(root, chest, armKeyframeDirections(key, suit, 1.0),
                      detail::armSegmentLengths(suit), 3);
}

void expectSameJoints(std::array<Vec3<Length>, 4> const& want,
                      std::array<Vec3<Length>, 4> const& got, std::string const& what) {
    for (std::size_t i = 0; i < 4; ++i) {
        SCOPED_TRACE(what + " joint " + std::to_string(i));
        expectNear(want[i], got[i], k_tol);
    }
}

TEST(ArmPoseTubeLiftTest, TheIdleArmBlendsToTheSwitchLiftByTheLiftWeight) {
    for (suit::SuitType const suit : k_suits) {
        TubeLayoutState const layout = layouts(suit).front();
        double const d_ms = switchNs(suit) / 1e6;
        for (bool const incoming : {true, false}) {
            Switching const s = switching(layout, incoming);
            WeaponAim const aim = aimAt(s.state, 0.0);
            bool saw_full = false;
            for (int ms = 0; ms <= static_cast<int>(d_ms); ms += 5) {
                TickPoint const now = k_now + static_cast<std::int64_t>(ms) * 1'000'000 * ns;
                ArmPose const pose = armPose(s.state, aim, now, {}, {}, s.presentation);
                ASSERT_EQ(pose.segment_count, 3);
                double const lift = tubeLiftWeight(s.state, now, s.presentation);
                std::array<Vec3<Length>, 4> const idle =
                    keyframeJoints(s.state, aim, pose.joint[0], ArmKeyframe::k_idle);
                std::array<Vec3<Length>, 4> const up =
                    keyframeJoints(s.state, aim, pose.joint[0], ArmKeyframe::k_switch_lift);
                std::string const what = std::string(suit::name(suit)) +
                                         (incoming ? " in " : " out ") + std::to_string(ms);
                if (lift == 1.0) saw_full = true;
                expectSameJoints(blendArmJoints(idle, up, detail::armSegmentLengths(suit), 3, lift,
                                                torsoSkeletonPose(s.state, aim.frame, {})
                                                    .bones[toUnderlying(Bone::k_chest)]),
                                 pose.joint, what);
                if (lift == 0.0) expectSameJoints(idle, pose.joint, what + " rest");
                if (lift == 1.0) expectSameJoints(up, pose.joint, what + " lifted");
            }
            EXPECT_TRUE(saw_full) << suit::name(suit);
        }
    }
}

// A windup, a throw, a return, a carried flag and the grapple's ready pose ignore the lift: the
// arm mid-switch is the arm of the same state long after the switch.
TEST(ArmPoseTubeLiftTest, AWindupThrowReturnCarriedFlagOrReadyNeverLifts) {
    NanosecondI64 const reload = weapon::describe(weapon::k_default_arm_throw).cooldown;
    for (suit::SuitType const suit : k_suits) {
        TubeLayoutState const layout = layouts(suit).front();
        Switching const base = switching(layout, false);
        TickPoint const mid = atShare(suit, 0.5);
        ASSERT_EQ(tubeLiftWeight(base.state, mid, base.presentation), 1.0);
        TickPoint const later = k_now + 10'000'000'000 * ns;
        ASSERT_EQ(tubeLiftWeight(base.state, later, base.presentation), 0.0);

        struct Case {
            std::string name;
            PlayerState state;
            std::vector<FlagState> flags;
        };
        std::vector<Case> cases;
        {
            Case c{"windup", base.state, {}};
            c.state.live.arm.charge_ns = k_arm_spinup_ns / 2;
            cases.push_back(c);
        }
        {
            Case c{"throw", base.state, {}};
            c.state.live.arm.cooldown_remaining = reload - k_arm_throw_swing_ns / 2;
            cases.push_back(c);
        }
        {
            Case c{"return", base.state, {}};
            c.state.live.arm.cooldown_remaining =
                reload - k_arm_throw_swing_ns - k_arm_throw_return_ns / 2;
            cases.push_back(c);
        }
        {
            Case c{"carried flag", base.state, {}};
            c.state.live.arm.item = ArmItem::k_flag;
            c.state.spawn.agent_id = 5;
            c.state.spawn.team_id = 2;
            FlagState flag;
            flag.spawn.team_id = 1;
            flag.live.phase = FlagPhase::k_carried;
            flag.live.holder = c.state.spawn.agent_id;
            c.flags.push_back(flag);
            cases.push_back(c);
        }
        {
            Case c{"grapple ready", base.state, {}};
            c.state.live.arm.item = ArmItem::k_grapple;
            cases.push_back(c);
        }
        for (Case const& c : cases) {
            WeaponAim const aim = aimAt(c.state, 0.0);
            std::span<FlagState const> const flags{c.flags};
            ArmPose const during = armPose(c.state, aim, mid, flags, {}, base.presentation);
            ArmPose const after = armPose(c.state, aim, later, flags, {}, base.presentation);
            ASSERT_EQ(during.segment_count, after.segment_count) << c.name;
            for (std::size_t i = 0; i <= during.segment_count; ++i) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + c.name);
                expectNear(after.joint[i], during.joint[i], k_tol);
            }
        }
    }
}

// A side arm never rides a tube, and every stow slot a suit has carries a small gun.
TEST(TubeSlotGunsTest, EverySlotASuitHasStowsSmallGunsAndNoSideArm) {
    int slots = 0;
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            std::vector<weapon::WeaponType> const guns = tubeSlotGuns(suit, slot);
            if (guns.empty()) continue;
            ++slots;
            EXPECT_EQ(std::find(guns.begin(), guns.end(), weapon::WeaponType::k_ball_launcher),
                      guns.end())
                << suit::name(suit) << " slot " << static_cast<int>(slot);
            EXPECT_NE(std::find(guns.begin(), guns.end(), weapon::WeaponType::k_chaingun_s),
                      guns.end())
                << suit::name(suit) << " slot " << static_cast<int>(slot);
        }
    }
    EXPECT_GT(slots, 0);
}

// Each slot of a suit carries exactly the small and medium guns its carrier takes; a slot the suit
// lacks carries nothing.
TEST(TubeSlotGunsTest, ASlotCarriesWhatItsCarrierTakesAndAMissingSlotNothing) {
    using Category = weapon::WeaponCategoryType;
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            std::vector<weapon::WeaponType> const guns = tubeSlotGuns(suit, slot);
            if (!tubeArm(suit, slot, TubeSide::k_right).has_value()) {
                EXPECT_TRUE(guns.empty()) << suit::name(suit);
                continue;
            }
            Category const carrier =
                slot == StowSlot::k_small ? Category::k_small : Category::k_medium;
            std::vector<weapon::WeaponType> want;
            for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count);
                 ++i) {
                auto const w = static_cast<weapon::WeaponType>(i);
                Category const own = weapon::category(w);
                bool const stowable = own == Category::k_small || own == Category::k_medium;
                if (stowable && carrierTakes(carrier, own)) want.push_back(w);
            }
            EXPECT_EQ(guns, want) << suit::name(suit) << " slot " << static_cast<int>(slot);
        }
    }
}

}  // namespace
}  // namespace unbound
