/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/suit/suit_geometry.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

ThrusterLayout layoutOf(suit::SuitType t) {
    return derivedThrusterLayout(t, k_suit_geometry_inputs[toUnderlying(t)].body_proportions);
}

TEST(SuitThrustersTest, CountsAreTheLayoutsEntries) {
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_EQ(suitThrusters(t).size(), thrusterEntries(layoutOf(t))) << suit::name(t);
        EXPECT_LE(suitThrusters(t).size(), k_max_thrusters) << suit::name(t);
    }
}

static_assert(suitThrusters(suit::SuitType::k_heavy).size() ==
                  thrusterEntries(derivedThrusterLayout(
                      suit::SuitType::k_heavy,
                      suitGeometry(suit::SuitType::k_heavy).body_proportions)),
              "TablesAreConstexpr");

TEST(SuitThrustersTest, PodCountIsTwiceEachSuitsOwnThrusterCount) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_EQ(suitThrusters(suit).size(),
                  2 * static_cast<std::size_t>(suit::describe(suit).thruster_count))
            << suit::name(suit);
    }
}

TEST(SuitThrustersTest, FirstEntryIsAlwaysAMain) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(suit);
        ASSERT_FALSE(thrusters.empty());
        EXPECT_EQ(thrusters.front().role, ThrusterRole::k_main_lower);
    }
}

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

MilliMeterI32 absMm(MilliMeterI32 v) { return v < 0 * mm ? -v : v; }

TEST(SuitGeometryTest, RowTypeMatchesTheSuitItIsLookedUpBy) {
    for (suit::SuitType const t : k_suits) EXPECT_EQ(suitGeometry(t).type, t) << suit::name(t);
}

TEST(SuitGeometryTest, EyeHeightLiesInTheUpperHalfOfTheCapsule) {
    for (suit::SuitType const t : k_suits) {
        MilliMeterI32 const height = suit::describe(t).height;
        EXPECT_LT(height, 2 * suitGeometry(t).eye_height) << suit::name(t);
        EXPECT_LT(suitGeometry(t).eye_height, height) << suit::name(t);
    }
}

TEST(SuitThrustersTest, EntriesComeInMirrorPairsLeftFirst) {
    for (suit::SuitType const t : k_suits) {
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        ASSERT_EQ(thrusters.size() % 2, 0u) << suit::name(t);
        for (std::size_t i = 0; i < thrusters.size(); i += 2) {
            ThrusterGeometry const& left = thrusters[i];
            ThrusterGeometry const& right = thrusters[i + 1];
            EXPECT_EQ(left.side, ThrusterSide::k_left) << suit::name(t);
            EXPECT_EQ(right.side, ThrusterSide::k_right) << suit::name(t);
            EXPECT_EQ(left.role, right.role) << suit::name(t);
            EXPECT_EQ(left.radius, right.radius) << suit::name(t);
            EXPECT_EQ(right.center, mirroredAcrossRight(left.center)) << suit::name(t);
        }
        for (ThrusterGeometry const& thruster : thrusters) {
            EXPECT_GT(thruster.radius, 0 * mm) << suit::name(t);
        }
    }
}

TEST(SuitGeometryTest, ArmSegmentsArePositiveAndRootSitsBehindBetweenWaistAndEye) {
    for (suit::SuitType const t : k_suits) {
        ArmGeometry const& arm = suitGeometry(t).arm;
        EXPECT_GT(arm.segment_radius, 0 * mm) << suit::name(t);
        for (MilliMeterI32 const length : arm.segment_lengths) {
            EXPECT_LT(arm.segment_radius, length) << suit::name(t);
        }
        EXPECT_LT(arm.root.forward, 0 * mm) << suit::name(t);
        EXPECT_LT(suit::describe(t).height, 2 * arm.root.up) << suit::name(t);
        EXPECT_LT(arm.root.up, suitGeometry(t).eye_height) << suit::name(t);
    }
}

TEST(ThrowOffsetTest, EqualsTheRowsThrowOffsetAndSitsRight) {
    for (suit::SuitType const t : k_suits) {
        EXPECT_EQ(throwOffset(t), suitGeometry(t).throw_offset) << suit::name(t);
        EXPECT_GT(throwOffset(t).right, 0 * mm) << suit::name(t);
    }
}

// -- Attachments derived from the body ----------------

BodyPart const& bodyCenterPart(suit::SuitType t, BodyPartKind kind) {
    return suitBody(t)[toUnderlying(kind)];
}

BodyPart const& bodyRightPart(suit::SuitType t, BodyPartKind kind) {
    return suitBody(t)[k_body_center_part_count + k_body_side_part_count +
                       static_cast<std::size_t>(toUnderlying(kind) -
                                                toUnderlying(BodyPartKind::k_shoulder_joint))];
}

// The right twin of `role` in `t`'s table (`k_max_thrusters` when absent).
std::size_t rightTwinOf(suit::SuitType t, ThrusterRole role) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(t);
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (pods[i].role == role && pods[i].side == ThrusterSide::k_right) return i;
    }
    return k_max_thrusters;
}

// The bottom-row mains: every ball's top `mainThrusterDrop` below belt height (`abdomen_joint_up`),
// its centre behind the pack's rear face.
TEST(SuitAttachmentTest, TheBottomRowMainsTopTheDropBelowBeltHeightBehindThePack) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        int bottom_row = 0;
        for (ThrusterGeometry const& pod : suitThrusters(t)) {
            if (pod.role != ThrusterRole::k_main_lower &&
                pod.role != ThrusterRole::k_main_lower_outer) {
                continue;
            }
            ++bottom_row;
            EXPECT_EQ(pod.center.up + pod.radius, p.abdomen_joint_up - mainThrusterDrop(t))
                << suit::name(t);
            EXPECT_LT(pod.center.forward, bodyLandmarks(p).backpack_rear) << suit::name(t);
        }
        EXPECT_GT(bottom_row, 0) << suit::name(t);
    }
}

// The shoulder orbs: the outermost chest-borne twin, behind the body's axis, above the drawn
// shoulder joint.
TEST(SuitAttachmentTest, ShoulderOrbsAreTheOutermostChestTwinsBehindAndAboveTheJoint) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        std::size_t const i = rightTwinOf(t, ThrusterRole::k_shoulder);
        ASSERT_LT(i, k_max_thrusters) << suit::name(t);
        ThrusterGeometry const& pod = suitThrusters(t)[i];
        EXPECT_GT(pod.center.up, p.shoulder_up + p.shoulder_joint_radius) << suit::name(t);
        EXPECT_LT(pod.center.forward, 0 * mm) << suit::name(t);
        for (ThrusterGeometry const& other : suitThrusters(t)) {
            if (other.side != ThrusterSide::k_right || thrusterBone(other) != Bone::k_chest)
                continue;
            EXPECT_LE(other.center.right, pod.center.right) << suit::name(t);
        }
    }
}

// The heel orbs: every heel twin at the same height and setback, the outer one outside the
// foot's axis and the heavy's inner one inside it, both at or below the ankle.
TEST(SuitAttachmentTest, HeelOrbsSitAtTheHeelBelowTheAnkleOutsideAndInsideTheFootsAxis) {
    for (suit::SuitType const t : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        std::size_t const outer_index = rightTwinOf(t, ThrusterRole::k_heel_outer);
        ASSERT_LT(outer_index, k_max_thrusters) << suit::name(t);
        ThrusterGeometry const& outer = suitThrusters(t)[outer_index];
        EXPECT_GT(outer.center.right, p.hip_half_width) << suit::name(t);
        std::size_t const inner_index = rightTwinOf(t, ThrusterRole::k_heel_inner);
        if (inner_index == k_max_thrusters) continue;
        ThrusterGeometry const& inner = suitThrusters(t)[inner_index];
        EXPECT_EQ(inner.center.up, outer.center.up) << suit::name(t);
        EXPECT_EQ(inner.center.forward, outer.center.forward) << suit::name(t);
        EXPECT_LT(inner.center.right, p.hip_half_width) << suit::name(t);
        EXPECT_GT(inner.center.right, 0 * mm) << suit::name(t);
    }
}

// The root keeps its constexpr rules and rests on the drawn yoke (its outside distance in [0, r]),
// on the centre plane without a large carrier and right of it with one, the large arm its twin.
TEST(SuitAttachmentTest, ArmRootRestsOnTheYokeRightOfCentreOnlyWithALargeCarrier) {
    double const r = static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm));
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        FrameOffsetMm const root = g.arm.root;
        EXPECT_TRUE(armRootRelationsHold(g.body_proportions, suit::describe(t).capacity, root))
            << suit::name(t);
        BodyPart const& yoke = bodyCenterPart(t, BodyPartKind::k_yoke);
        double const outside =
            bodyPartOutsideMm(yoke, static_cast<double>(root.right.numerical_value_in(mm)),
                              static_cast<double>(root.forward.numerical_value_in(mm)),
                              static_cast<double>(root.up.numerical_value_in(mm)));
        EXPECT_GE(outside, 0.0) << suit::name(t);
        EXPECT_LE(outside, r) << suit::name(t);
        if (suit::describe(t).capacity.large > 0) {
            EXPECT_GT(root.right, 0 * mm) << suit::name(t);
            EXPECT_EQ(g.carriers.large_arm.root, mirroredAcrossRight(root)) << suit::name(t);
        } else {
            EXPECT_EQ(root.right, 0 * mm) << suit::name(t);
        }
    }
}

// The multiple of 5 mm nearest `v` strictly below (`down`) or strictly above it.
MilliMeterI32 fiveStrictly(MilliMeterI32 v, bool down) {
    I32 const x = v.numerical_value_in(mm);
    I32 const floor5 = x >= 0 ? x - (x % 5) : x - (((x % 5) + 5) % 5);
    if (down) return (floor5 == x ? x - 5 : floor5) * mm;
    return (floor5 + 5) * mm;
}

// Each constexpr root rule rejects a root that breaks only it.
TEST(ArmRootRelationsHoldTest, RejectsARootThatBreaksOneRule) {
    MilliMeterI32 const r = k_utility_arm_segment_radius;
    for (suit::SuitType const t : k_suits) {
        SCOPED_TRACE(suit::name(t));
        BodyProportions const& p = suitGeometry(t).body_proportions;
        suit::WeaponCapacity const& cap = suit::describe(t).capacity;
        FrameOffsetMm const row = suitGeometry(t).arm.root;
        ASSERT_TRUE(armRootRelationsHold(p, cap, row));
        FrameOffsetMm below = row;
        below.up = fiveStrictly(p.shoulder_up, true);
        EXPECT_FALSE(armRootRelationsHold(p, cap, below));
        MilliMeterI32 const yoke_top = p.yoke_bottom_up + (2 * p.yoke_half.up) + (p.inflation / 2);
        FrameOffsetMm above = row;
        above.up = fiveStrictly(yoke_top + r, false);
        EXPECT_FALSE(armRootRelationsHold(p, cap, above));
        FrameOffsetMm at_neck = row;
        at_neck.forward = fiveStrictly(-(p.neck_radius + (p.inflation / 2)), false) - 5 * mm;
        EXPECT_FALSE(armRootRelationsHold(p, cap, at_neck));
        FrameOffsetMm side = row;
        side.right = cap.large > 0 ? 0 * mm : 5 * mm;
        EXPECT_FALSE(armRootRelationsHold(p, cap, side));
        for (int c = 0; c < 3; ++c) {
            FrameOffsetMm off = row;
            MilliMeterI32& v = c == 0 ? off.right : c == 1 ? off.forward : off.up;
            v = v + 1 * mm;
            EXPECT_FALSE(armRootRelationsHold(p, cap, off)) << "component " << c;
        }
    }
}

// A hand-made layout of three pairs (radii and positions arbitrary but valid).
constexpr ThrusterLayout k_hand_made_layout{
    .pod_radius = 30 * mm,
    .right = {{
        {.role = ThrusterRole::k_main_lower,
         .center = {.right = 40 * mm, .forward = -150 * mm, .up = 1000 * mm}},
        {.role = ThrusterRole::k_shoulder,
         .center = {.right = 200 * mm, .forward = -200 * mm, .up = 1500 * mm}},
        {.role = ThrusterRole::k_heel_outer,
         .center = {.right = 180 * mm, .forward = -120 * mm, .up = 100 * mm}},
    }},
    .pair_count = 3};

TEST(MakeSuitGeometryTest, TheStowFloorIsThePacksBottom) {
    SuitGeometry const& light = suitGeometry(suit::SuitType::k_light);
    SuitGeometryInputs const in{
        .type = light.type,
        .body_proportions = light.body_proportions,
        .arm_root = {.right = 0 * mm, .forward = -150 * mm, .up = 1500 * mm}};
    SuitGeometry const made = makeSuitGeometry(in);
    EXPECT_EQ(made.stow_floor_up, bodyLandmarks(in.body_proportions).backpack_bottom);
    EXPECT_EQ(made.body, buildBody(in.body_proportions));
    EXPECT_EQ(made.core_body, buildCoreBody(in.body_proportions));
    EXPECT_EQ(made.eye_height, in.body_proportions.eye_up);
    EXPECT_EQ(made.arm.root, in.arm_root);
}

// -- Carrier arms and rests ------------------------

using Category = weapon::WeaponCategoryType;
constexpr FrameOffsetMm k_any_arm_root{.right = 150 * mm, .forward = -210 * mm, .up = 1700 * mm};
constexpr MilliMeterI32 k_any_l = 260 * mm;

TEST(DerivedCarrierArmsTest, TheLargeArmIsPresentExactlyWithALargeCarrier) {
    for (U8 large = 0; large <= 1; ++large) {
        suit::WeaponCapacity const capacity{.sidearm = 1, .small = 1, .medium = 1, .large = large};
        CarrierArms const arms = derivedCarrierArms(capacity, k_any_arm_root, k_any_l);
        if (large == 0) {
            EXPECT_EQ(arms.large_arm.segment_count, 0);
            EXPECT_EQ(arms.large_arm.segment_length, 0 * mm);
            EXPECT_EQ(arms.large_arm.segment_radius, 0 * mm);
        } else {
            EXPECT_EQ(arms.large_arm.segment_count, k_carrier_large_segment_count);
            EXPECT_EQ(arms.large_arm.segment_length, k_any_l);
            EXPECT_EQ(arms.large_arm.segment_radius, k_utility_arm_segment_radius);
        }
        EXPECT_EQ(arms.large_arm.root, mirroredAcrossRight(k_any_arm_root))
            << "the large arm keeps its root";
    }
    EXPECT_EQ(k_carrier_large_segment_count, 2);
}

TEST(SuitCarriersTest, EachSuitsLargeArmIsDerivedAndPresentExactlyPerItsCapacity) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        suit::WeaponCapacity const& capacity = suit::describe(t).capacity;
        EXPECT_EQ(g.carriers, derivedCarrierArms(capacity, g.arm.root, g.arm.segment_lengths[0]))
            << suit::name(t);
        EXPECT_EQ(g.carriers.large_arm.segment_count > 0, capacity.large > 0) << suit::name(t);
        if (g.carriers.large_arm.segment_count == 0) continue;
        EXPECT_GT(g.carriers.large_arm.segment_radius, 0 * mm) << suit::name(t);
        EXPECT_LT(g.carriers.large_arm.segment_radius, g.carriers.large_arm.segment_length)
            << suit::name(t);
    }
    EXPECT_EQ(suitGeometry(suit::SuitType::k_light).carriers.large_arm.segment_count, 0);
    EXPECT_EQ(suitGeometry(suit::SuitType::k_medium).carriers.large_arm.segment_count, 0);
    EXPECT_GT(suitGeometry(suit::SuitType::k_heavy).carriers.large_arm.segment_count, 0);
}

// The root on the centre plane without a large carrier, right of it with one; the large arm its
// twin.
TEST(SuitGeometryTest, UtilityArmRootAndRadiusAreDerivedPerSuit) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        EXPECT_EQ(g.arm.segment_radius, k_utility_arm_segment_radius) << suit::name(t);
        if (suit::describe(t).capacity.large == 0) {
            EXPECT_EQ(g.arm.root.right, 0 * mm) << suit::name(t);
        } else {
            EXPECT_GT(g.arm.root.right, 0 * mm) << suit::name(t);
            EXPECT_EQ(g.carriers.large_arm.root, mirroredAcrossRight(g.arm.root)) << suit::name(t);
            EXPECT_EQ(g.carriers.large_arm.segment_length, g.arm.segment_lengths[0])
                << suit::name(t);
        }
    }
}

TEST(MakeSuitGeometryTest, CopiesTheThrowOffsetAndDerivesCarriersAndAnchors) {
    SuitGeometryInputs const in = k_suit_geometry_inputs[toUnderlying(suit::SuitType::k_medium)];
    SuitGeometry const g = makeSuitGeometry(in);
    EXPECT_EQ(g.throw_offset, in.throw_offset);
    EXPECT_EQ(g.carriers, derivedCarrierArms(suit::describe(in.type).capacity, g.arm.root,
                                             k_utility_arm_weapon_segment_length));
    EXPECT_EQ(g.arm.hang, in.arm_hang);
}

// The throw offset is the row's literal: any other offset passed in comes back unchanged.
TEST(MakeSuitGeometryTest, AnotherThrowOffsetIsReturnedAsGiven) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometryInputs in = k_suit_geometry_inputs[toUnderlying(t)];
        FrameOffsetMm const other{.right = in.throw_offset.right + 17 * mm,
                                  .forward = in.throw_offset.forward + 31 * mm,
                                  .up = in.throw_offset.up - 5 * mm};
        in.throw_offset = other;
        EXPECT_EQ(makeSuitGeometry(in).throw_offset, other) << suit::name(t);
    }
}

// Every shipped throw offset lies inside the 90 degree, 16:9 first-person frame with the documented
// margin: right in (0, 0.8 forward], up in [0, 0.5 forward].
TEST(ThrowOffsetTest, LiesInsideTheFirstPersonFrameOnEverySuit) {
    for (suit::SuitType const t : k_suits) {
        FrameOffsetMm const o = throwOffset(t);
        EXPECT_GT(o.right, 0 * mm) << suit::name(t);
        EXPECT_GT(o.forward, 0 * mm) << suit::name(t);
        EXPECT_LE(5 * o.right, 4 * o.forward) << suit::name(t);
        EXPECT_GE(o.up, 0 * mm) << suit::name(t);
        EXPECT_LE(2 * o.up, o.forward) << suit::name(t);
    }
}

// At a level aim the throw offset is within the utility arm's reach of the eye-relative root.
TEST(ThrowOffsetTest, IsWithinTheArmsReachOfTheEyeRelativeRootAtLevelAim) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        FrameOffsetMm const eye = eyeRestPoint(g.body_proportions);
        FrameOffsetMm const o = throwOffset(t);
        double const dr = (g.arm.root.right - eye.right - o.right).numerical_value_in(mm);
        double const df = (g.arm.root.forward - eye.forward - o.forward).numerical_value_in(mm);
        double const du = (g.arm.root.up - eye.up - o.up).numerical_value_in(mm);
        double const reach =
            (g.arm.segment_lengths[0] + g.arm.segment_lengths[1] + g.arm.segment_lengths[2])
                .numerical_value_in(mm);
        EXPECT_LT(std::sqrt((dr * dr) + (df * df) + (du * du)), reach) << suit::name(t);
    }
}

// The row check rejects a throw offset that breaks one frame or reach relation, and accepts the
// shipped one.
TEST(SuitGeometryRowHoldsTest, RejectsAThrowOffsetOutsideTheFrameOrOutOfReach) {
    for (suit::SuitType const t : k_suits) {
        std::size_t const index = toUnderlying(t);
        SuitGeometry const& shipped = suitGeometry(t);
        ASSERT_TRUE(detail::suitGeometryRowHolds(shipped, index)) << suit::name(t);
        FrameOffsetMm const o = shipped.throw_offset;
        std::array<FrameOffsetMm, 6> const broken = {
            FrameOffsetMm{.right = 0 * mm, .forward = o.forward, .up = o.up},
            FrameOffsetMm{.right = o.right, .forward = 0 * mm, .up = 0 * mm},
            FrameOffsetMm{.right = o.forward, .forward = o.forward, .up = o.up},
            FrameOffsetMm{.right = o.right, .forward = o.forward, .up = -1 * mm},
            FrameOffsetMm{.right = o.right, .forward = o.forward, .up = o.forward},
            FrameOffsetMm{.right = o.right, .forward = 3000 * mm, .up = o.up},
        };
        for (std::size_t i = 0; i < broken.size(); ++i) {
            SuitGeometry row = shipped;
            row.throw_offset = broken[i];
            EXPECT_FALSE(detail::suitGeometryRowHolds(row, index))
                << suit::name(t) << " case " << i;
        }
    }
}

// --- The arm, release offset and hang angle ---

// Two 200 mm weapon-arm segments and the 400 mm hand segment.
TEST(UtilityArmGeometryTest, EverySuitHasTwoEqualSegmentsTheHandSegmentAndTheSharedRadius) {
    EXPECT_EQ(k_utility_arm_weapon_segment_length, 200 * mm);
    EXPECT_EQ(k_utility_arm_hand_segment_length, 400 * mm);
    EXPECT_EQ(k_utility_arm_segment_radius, 35 * mm);
    for (suit::SuitType const t : k_suits) {
        std::array<MilliMeterI32, 3> const& lengths = suitGeometry(t).arm.segment_lengths;
        EXPECT_EQ(lengths[0], k_utility_arm_weapon_segment_length) << suit::name(t);
        EXPECT_EQ(lengths[1], k_utility_arm_weapon_segment_length) << suit::name(t);
        EXPECT_EQ(lengths[2], k_utility_arm_hand_segment_length) << suit::name(t);
        EXPECT_EQ(suitGeometry(t).arm.segment_radius, k_utility_arm_segment_radius)
            << suit::name(t);
    }
}

TEST(UtilityArmGeometryTest, IdleTiltBackIsAMultipleOfFiveDegreesWithinAQuarterTurn) {
    for (suit::SuitType const t : k_suits) {
        auto const theta = suitGeometry(t).arm.idle_tilt_back.numerical_value_in(deg);
        EXPECT_GE(theta, 0) << suit::name(t);
        EXPECT_LE(theta, 90) << suit::name(t);
        EXPECT_EQ(theta % 5, 0) << suit::name(t);
    }
}

TEST(SuitCarriersTest, TheLargeArmIsTheWeaponArm) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        CarrierArms const& c = g.carriers;
        if (c.large_arm.segment_count > 0) {
            EXPECT_EQ(c.large_arm.segment_length, g.arm.segment_lengths[0]);
            EXPECT_EQ(c.large_arm.segment_radius, k_utility_arm_segment_radius);
        }
    }
}

// --- derivedThrusters ---

TEST(DerivedThrustersTest, SuitThrustersIsTheRowsDerivedPrefix) {
    for (suit::SuitType const t : k_suits) {
        std::array<ThrusterGeometry, k_max_thrusters> const derived = derivedThrusters(layoutOf(t));
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        ASSERT_EQ(thrusters.size(), thrusterEntries(layoutOf(t))) << suit::name(t);
        for (std::size_t i = 0; i < thrusters.size(); ++i) {
            EXPECT_EQ(thrusters[i], derived[i]) << suit::name(t) << " " << i;
        }
    }
}

// --- Proportions, the paragraph on k_suit_geometries ---

// `part` is between `low` and `high` percent of `total`.
bool withinPercent(MilliMeterI32 part, MilliMeterI32 total, int low, int high) {
    return low * total <= 100 * part && 100 * part <= high * total;
}

TEST(SuitProportionsTest, TwiceTheInflationPlusTheStatureIsTheSuitHeight) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_EQ(2 * p.inflation + p.stature, suit::describe(t).height) << suit::name(t);
        EXPECT_GT(p.inflation, 0 * mm) << suit::name(t);
    }
}

TEST(SuitProportionsTest, JointHeightsRiseFromTheCoreSoleToTheHead) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        std::array<MilliMeterI32, 11> const ordered = {
            p.inflation, p.ankle_up,         p.knee_up,        p.crotch_up,
            p.hip_up,    p.abdomen_joint_up, p.chest_joint_up, p.shoulder_up,
            p.neck_up,   p.head_joint_up,    p.eye_up};
        for (std::size_t i = 1; i < ordered.size(); ++i) {
            EXPECT_LT(ordered[i - 1], ordered[i]) << suit::name(t) << " " << i;
        }
        EXPECT_LT(p.chin_up, p.head_joint_up) << suit::name(t);
        EXPECT_LT(p.chin_up, p.eye_up) << suit::name(t);
        EXPECT_LT(p.eye_up, p.inflation + p.stature) << suit::name(t);
    }
}

TEST(SuitProportionsTest, HeightsFollowTheAthleticStatureFractions) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        MilliMeterI32 const d = p.inflation;
        MilliMeterI32 const s = p.stature;
        EXPECT_TRUE(withinPercent(p.hip_up - d, s, 51, 55)) << suit::name(t);
        EXPECT_TRUE(withinPercent(p.knee_up - d, s, 27, 30)) << suit::name(t);
        EXPECT_TRUE(withinPercent(p.shoulder_up - d, s, 80, 84)) << suit::name(t);
        EXPECT_TRUE(withinPercent(p.eye_up - d, s, 92, 95)) << suit::name(t);
        EXPECT_TRUE(withinPercent(p.upper_arm_length + p.forearm_length, s, 31, 35))
            << suit::name(t);
    }
}

TEST(SuitProportionsTest, ThighAndShinDifferByAtMostATenthOfTheLonger) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        MilliMeterI32 const thigh = p.hip_up - p.knee_up;
        MilliMeterI32 const shin = p.knee_up - p.ankle_up;
        EXPECT_GT(thigh, 0 * mm) << suit::name(t);
        EXPECT_GT(shin, 0 * mm) << suit::name(t);
        EXPECT_LE(10 * absMm(thigh - shin), std::max(thigh, shin)) << suit::name(t);
    }
}

TEST(SuitProportionsTest, TheForearmIsShorterThanTheUpperArm) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_LT(p.forearm_length, p.upper_arm_length) << suit::name(t);
    }
}

TEST(SuitProportionsTest, TheHeadIsElevenToThirteenAndAHalfPercentAndTheNeckShort) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        MilliMeterI32 const head = p.inflation + p.stature - p.chin_up;
        EXPECT_LE(110 * p.stature, 1000 * head) << suit::name(t);
        EXPECT_LE(1000 * head, 135 * p.stature) << suit::name(t);
        EXPECT_LE(20 * (p.chin_up - p.neck_up), p.stature) << suit::name(t);
    }
}

TEST(SuitProportionsTest, TheCoreClearsItselfAtTheWaistAndBetweenTheThighs) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_GE(p.abdomen_joint_up, p.hip_up + p.hip_joint_radius + 20 * mm) << suit::name(t);
        EXPECT_GE(2 * (p.hip_half_width - p.thigh_radius.start), 20 * mm) << suit::name(t);
    }
}

TEST(SuitProportionsTest, CapsulesTaper) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        for (TaperedRadius const r :
             {p.upper_arm_radius, p.forearm_radius, p.thigh_radius, p.shin_radius}) {
            EXPECT_LE(r.end, r.start) << suit::name(t);
        }
    }
}

TEST(SuitProportionsTest, EveryRowKeepsTheDocumentedProportions) {
    for (suit::SuitType const t : k_suits) {
        EXPECT_TRUE(detail::proportionsHold(suitGeometry(t))) << suit::name(t);
    }
}

TEST(SuitProportionsTest, BodyMeasuresGrowFromLightToMediumToHeavy) {
    for (std::size_t i = 1; i < k_suits.size(); ++i) {
        BodyProportions const& a = suitGeometry(k_suits[i - 1]).body_proportions;
        BodyProportions const& b = suitGeometry(k_suits[i]).body_proportions;
        SCOPED_TRACE(suit::name(k_suits[i]));
        EXPECT_LT(a.stature, b.stature);
        EXPECT_LT(a.inflation, b.inflation);
        EXPECT_LT(a.shoulder_half_width, b.shoulder_half_width);
        EXPECT_LT(a.hip_half_width, b.hip_half_width);
        EXPECT_LT(a.chest.top_half_right, b.chest.top_half_right);
        EXPECT_LT(a.neck_radius, b.neck_radius);
        EXPECT_LT(a.upper_arm_length, b.upper_arm_length);
        EXPECT_LT(a.forearm_length, b.forearm_length);
        EXPECT_LT(a.thigh_radius.start, b.thigh_radius.start);
        MilliMeterI32 const head_a = a.inflation + a.stature - a.chin_up;
        MilliMeterI32 const head_b = b.inflation + b.stature - b.chin_up;
        EXPECT_LE(head_b.numerical_value_in(mm) * a.stature.numerical_value_in(mm),
                  head_a.numerical_value_in(mm) * b.stature.numerical_value_in(mm));
    }
}

TEST(SuitProportionsTest, ThePredicatesRejectARowThatBreaksARelation) {
    SuitGeometry row = suitGeometry(suit::SuitType::k_medium);
    row.body_proportions.forearm_length = row.body_proportions.upper_arm_length;
    EXPECT_FALSE(detail::proportionsHold(row));
    SuitGeometry tall = suitGeometry(suit::SuitType::k_medium);
    tall.body_proportions.stature += 1 * mm;
    EXPECT_FALSE(detail::proportionsHold(tall));
    EXPECT_TRUE(detail::proportionsGrowWithSuit(suitGeometry(suit::SuitType::k_light),
                                                suitGeometry(suit::SuitType::k_heavy)));
    EXPECT_FALSE(detail::proportionsGrowWithSuit(suitGeometry(suit::SuitType::k_heavy),
                                                 suitGeometry(suit::SuitType::k_light)));
}

TEST(SuitGeometryTest, TheEyeHeightIsTheMannequinsEye) {
    for (suit::SuitType const t : k_suits) {
        EXPECT_EQ(suitGeometry(t).eye_height, suitGeometry(t).body_proportions.eye_up)
            << suit::name(t);
    }
}

// --- thrusterEntries, derivedThrusters' formula, thrusterBone ---

TEST(ThrusterEntriesTest, IsTwiceThePairCount) {
    for (U8 pairs = 0; pairs <= k_max_thruster_pairs; ++pairs) {
        ThrusterLayout layout = k_hand_made_layout;
        layout.pair_count = pairs;
        EXPECT_EQ(int{thrusterEntries(layout)}, 2 * int{pairs});
    }
}

// Entry 2q is the mirrored left twin of right[q], 2q + 1 the right twin itself, both of the
// layout's radius and the twin's role; a zero tail.
void expectDerivedFormula(ThrusterLayout const& layout, std::string_view what) {
    std::array<ThrusterGeometry, k_max_thrusters> const t = derivedThrusters(layout);
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        ThrusterPlacement const& twin = layout.right[q];
        EXPECT_EQ(t[2 * q], (ThrusterGeometry{.center = mirroredAcrossRight(twin.center),
                                              .radius = layout.pod_radius,
                                              .side = ThrusterSide::k_left,
                                              .role = twin.role}))
            << what << " pair " << q;
        EXPECT_EQ(t[(2 * q) + 1], (ThrusterGeometry{.center = twin.center,
                                                    .radius = layout.pod_radius,
                                                    .side = ThrusterSide::k_right,
                                                    .role = twin.role}))
            << what << " pair " << q;
    }
    for (std::size_t i = thrusterEntries(layout); i < k_max_thrusters; ++i) {
        EXPECT_EQ(t[i], ThrusterGeometry{}) << what << " entry " << i;
    }
}

TEST(DerivedThrustersTest, EveryRowAndAHandMadeLayoutFollowTheDocumentedFormula) {
    for (suit::SuitType const t : k_suits) expectDerivedFormula(layoutOf(t), suit::name(t));
    expectDerivedFormula(k_hand_made_layout, "hand-made");
    ThrusterLayout empty = k_hand_made_layout;
    empty.pair_count = 0;
    expectDerivedFormula(empty, "no pairs");
}

bool isMainOrWaist(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_lower_outer ||
           role == ThrusterRole::k_main_upper || role == ThrusterRole::k_main_rear ||
           role == ThrusterRole::k_waist;
}

bool isMain(ThrusterRole role) { return isMainOrWaist(role) && role != ThrusterRole::k_waist; }

// The mains' `up` is `abdomen_joint_up - R - D` (plus a fixed step) and the waist's the largest
// main `up` plus `D + 2 R`: raising the abdomen joint raises exactly those orbs by as much.
TEST(DerivedThrusterLayoutTest, RaisingTheAbdomenJointRaisesTheMainsAndTheWaistByAsMuch) {
    constexpr I32 k_raise_mm = 10;
    for (suit::SuitType const t : k_suits) {
        BodyProportions p = k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
        ThrusterLayout const before = derivedThrusterLayout(t, p);
        p.abdomen_joint_up += k_raise_mm * mm;
        ThrusterLayout const after = derivedThrusterLayout(t, p);
        ASSERT_EQ(after.pair_count, before.pair_count) << suit::name(t);
        for (std::size_t q = 0; q < before.pair_count; ++q) {
            ThrusterPlacement const& b = before.right[q];
            ThrusterPlacement const& a = after.right[q];
            EXPECT_EQ(a.role, b.role) << suit::name(t) << " pair " << q;
            EXPECT_EQ(a.center.right, b.center.right) << suit::name(t) << " pair " << q;
            EXPECT_EQ(a.center.forward, b.center.forward) << suit::name(t) << " pair " << q;
            MilliMeterI32 const rise = isMainOrWaist(b.role) ? k_raise_mm * mm : 0 * mm;
            EXPECT_EQ(a.center.up - b.center.up, rise) << suit::name(t) << " pair " << q;
        }
    }
}

// The mains sit `c` behind the pack's rear face (`⌊L.backpack_rear - c⌋₅`): a deeper pack moves
// every main back and no other orb.
TEST(DerivedThrusterLayoutTest, ADeeperPackMovesTheMainsBackAndNothingElse) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions p = k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
        ThrusterLayout const before = derivedThrusterLayout(t, p);
        p.backpack_half_forward += 5 * mm;
        ASSERT_LT(
            bodyLandmarks(p).backpack_rear,
            bodyLandmarks(k_suit_geometry_inputs[toUnderlying(t)].body_proportions).backpack_rear)
            << suit::name(t);
        ThrusterLayout const after = derivedThrusterLayout(t, p);
        ASSERT_EQ(after.pair_count, before.pair_count) << suit::name(t);
        for (std::size_t q = 0; q < before.pair_count; ++q) {
            ThrusterPlacement const& b = before.right[q];
            ThrusterPlacement const& a = after.right[q];
            EXPECT_EQ(a.role, b.role) << suit::name(t) << " pair " << q;
            EXPECT_EQ(a.center.right, b.center.right) << suit::name(t) << " pair " << q;
            EXPECT_EQ(a.center.up, b.center.up) << suit::name(t) << " pair " << q;
            if (isMain(b.role)) {
                EXPECT_LT(a.center.forward, b.center.forward) << suit::name(t) << " pair " << q;
            } else {
                EXPECT_EQ(a.center.forward, b.center.forward) << suit::name(t) << " pair " << q;
            }
        }
    }
}

// No rule reads the pack's bottom face.
TEST(DerivedThrusterLayoutTest, ThePacksBottomMovesNoOrb) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions p = k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
        ThrusterLayout const before = derivedThrusterLayout(t, p);
        p.backpack_bottom_up -= 20 * mm;
        ThrusterLayout const after = derivedThrusterLayout(t, p);
        ASSERT_EQ(after.pair_count, before.pair_count) << suit::name(t);
        for (std::size_t q = 0; q < before.pair_count; ++q) {
            EXPECT_EQ(after.right[q], before.right[q]) << suit::name(t) << " pair " << q;
        }
    }
}

TEST(ThrusterBoneTest, HeelOrbsRideTheirSidesFootAndEveryOtherRoleTheChest) {
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        MilliMeterI32 const right = side == ThrusterSide::k_left ? -50 * mm : 50 * mm;
        auto const pod = [&](ThrusterRole role) {
            return ThrusterGeometry{.center = {.right = right, .forward = 0 * mm, .up = 300 * mm},
                                    .radius = 30 * mm,
                                    .side = side,
                                    .role = role};
        };
        for (ThrusterRole const role : {ThrusterRole::k_main_lower, ThrusterRole::k_main_upper,
                                        ThrusterRole::k_main_lower_outer, ThrusterRole::k_main_rear,
                                        ThrusterRole::k_shoulder, ThrusterRole::k_waist}) {
            EXPECT_EQ(thrusterBone(pod(role)), Bone::k_chest) << static_cast<int>(role);
        }
        Bone const foot = side == ThrusterSide::k_left ? Bone::k_left_foot : Bone::k_right_foot;
        EXPECT_EQ(thrusterBone(pod(ThrusterRole::k_heel_outer)), foot);
        EXPECT_EQ(thrusterBone(pod(ThrusterRole::k_heel_inner)), foot);
    }
}

int roleCount(std::span<ThrusterGeometry const> pods, ThrusterRole role) {
    return static_cast<int>(
        std::ranges::count_if(pods, [&](ThrusterGeometry const& g) { return g.role == role; }));
}

// A1: each suit's roles, a mirror pair each, in enum order (the documented role sets).
TEST(SuitThrustersTest, EachSuitCarriesItsDocumentedRolesInOrder) {
    using R = ThrusterRole;
    struct Row {
        suit::SuitType type;
        std::vector<ThrusterRole> roles;
    };
    for (Row const& row :
         {Row{suit::SuitType::k_light, {R::k_main_lower, R::k_shoulder}},
          Row{suit::SuitType::k_medium,
              {R::k_main_lower, R::k_main_upper, R::k_shoulder, R::k_heel_outer}},
          Row{suit::SuitType::k_heavy,
              {R::k_main_lower, R::k_main_upper, R::k_main_lower_outer, R::k_main_rear,
               R::k_shoulder, R::k_waist, R::k_heel_outer, R::k_heel_inner}}}) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(row.type);
        ASSERT_EQ(pods.size(), 2 * row.roles.size()) << suit::name(row.type);
        for (std::size_t q = 0; q < row.roles.size(); ++q) {
            EXPECT_EQ(pods[2 * q].role, row.roles[q]) << suit::name(row.type) << " " << q;
            EXPECT_EQ(pods[(2 * q) + 1].role, row.roles[q]) << suit::name(row.type) << " " << q;
        }
    }
}

TEST(SuitThrustersTest, AnyTwoPodsAreAtLeastTheSumOfTheirRadiiApart) {
    auto const sq = [](MilliMeterI32 v) {
        auto const n = static_cast<long long>(v.numerical_value_in(mm));
        return n * n;
    };
    for (suit::SuitType const t : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(t);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            for (std::size_t j = i + 1; j < pods.size(); ++j) {
                long long const dist_sq = sq(pods[i].center.right - pods[j].center.right) +
                                          sq(pods[i].center.forward - pods[j].center.forward) +
                                          sq(pods[i].center.up - pods[j].center.up);
                EXPECT_GE(dist_sq, sq(pods[i].radius + pods[j].radius))
                    << suit::name(t) << " " << i << " " << j;
            }
        }
    }
}

TEST(SuitThrustersTest, EveryRadiusIsTheRowsPositivePodRadius) {
    for (suit::SuitType const t : k_suits) {
        EXPECT_GT(layoutOf(t).pod_radius, 0 * mm) << suit::name(t);
        for (ThrusterGeometry const& pod : suitThrusters(t)) {
            EXPECT_EQ(pod.radius, layoutOf(t).pod_radius) << suit::name(t);
        }
    }
}

// The silhouette targets and the rows' graded proportions, as relations.

/// \brief `v` in whole millimetres, widened for cross products.
I64 mmOf(MilliMeterI32 v) { return I64{v.numerical_value_in(mm)}; }

/// \brief Whether `a_num / a_den < b_num / b_den`, as a cross product (positive denominators).
bool ratioLess(MilliMeterI32 a_num, MilliMeterI32 a_den, MilliMeterI32 b_num, MilliMeterI32 b_den) {
    return mmOf(a_num) * mmOf(b_den) < mmOf(b_num) * mmOf(a_den);
}

TEST(SilhouetteTargetTest, TheVTaperMinimumOrdersLightHeavyMedium) {
    EXPECT_LT(silhouetteTarget(suit::SuitType::k_light).v_taper_min_percent,
              silhouetteTarget(suit::SuitType::k_heavy).v_taper_min_percent);
    EXPECT_LT(silhouetteTarget(suit::SuitType::k_heavy).v_taper_min_percent,
              silhouetteTarget(suit::SuitType::k_medium).v_taper_min_percent);
}

TEST(SilhouetteTargetTest, TheHeavyAllowsTheLargestWaistShare) {
    I32 const heavy = silhouetteTarget(suit::SuitType::k_heavy).waist_share_max_percent;
    EXPECT_GT(heavy, silhouetteTarget(suit::SuitType::k_light).waist_share_max_percent);
    EXPECT_GT(heavy, silhouetteTarget(suit::SuitType::k_medium).waist_share_max_percent);
}

TEST(SilhouetteTargetTest, EveryFieldIsPositiveAndTheWaistShareBelowTheWholeChest) {
    for (suit::SuitType const t : k_suits) {
        SilhouetteTarget const target = silhouetteTarget(t);
        EXPECT_GT(target.v_taper_min_percent, 0) << suit::name(t);
        EXPECT_GT(target.chest_over_hip_min_percent, 0) << suit::name(t);
        EXPECT_GT(target.waist_share_max_percent, 0) << suit::name(t);
        EXPECT_LT(target.waist_share_max_percent, 100) << suit::name(t);
        EXPECT_EQ(silhouetteTarget(t), target) << suit::name(t);
    }
}

TEST(SuitProportionsTest, EachRowsSilhouetteMeetsItsTarget) {
    for (suit::SuitType const t : k_suits) {
        BodySilhouette const s = bodySilhouette(suitGeometry(t).body_proportions);
        SilhouetteTarget const target = silhouetteTarget(t);
        EXPECT_GE(100 * mmOf(s.shoulder), target.v_taper_min_percent * mmOf(s.hip))
            << suit::name(t);
        EXPECT_GE(100 * mmOf(s.chest), target.chest_over_hip_min_percent * mmOf(s.hip))
            << suit::name(t);
        EXPECT_LE(100 * mmOf(s.waist), target.waist_share_max_percent * mmOf(s.chest))
            << suit::name(t);
    }
}

TEST(SuitProportionsTest, SilhouettesAreGradedByClass) {
    BodySilhouette const l = bodySilhouette(suitGeometry(suit::SuitType::k_light).body_proportions);
    BodySilhouette const m =
        bodySilhouette(suitGeometry(suit::SuitType::k_medium).body_proportions);
    BodySilhouette const h = bodySilhouette(suitGeometry(suit::SuitType::k_heavy).body_proportions);
    EXPECT_TRUE(ratioLess(l.shoulder, l.hip, h.shoulder, h.hip));
    EXPECT_TRUE(ratioLess(h.shoulder, h.hip, m.shoulder, m.hip));
    EXPECT_TRUE(ratioLess(l.waist, l.chest, h.waist, h.chest));
    EXPECT_TRUE(ratioLess(m.waist, m.chest, h.waist, h.chest));
}

TEST(SuitProportionsTest, P1TheTorsoNarrowsDownward) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_GT(p.chest.top_half_right, p.chest.bottom_half_right) << suit::name(t);
        EXPECT_GE(p.chest.bottom_half_right, p.abdomen.top_half_right) << suit::name(t);
        EXPECT_GE(p.abdomen.top_half_right, p.abdomen.bottom_half_right) << suit::name(t);
        EXPECT_GE(p.abdomen.bottom_half_right, p.pelvis.top_half_right) << suit::name(t);
        EXPECT_GT(p.pelvis.top_half_right, p.pelvis.bottom_half_right) << suit::name(t);
        EXPECT_GE(p.chest.half_forward, p.abdomen.half_forward) << suit::name(t);
        EXPECT_GE(p.abdomen.half_forward, p.pelvis.half_forward) << suit::name(t);
    }
}

TEST(SuitProportionsTest, P2ThePelvisIsAVBetweenTheThighs) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_LE(p.pelvis.bottom_half_right, p.hip_half_width - (p.thigh_radius.start / 2))
            << suit::name(t);
    }
}

TEST(SuitProportionsTest, P3TheTelescopedExtensionsStayInsideTheirNeighbours) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_LE(p.chest_joint_up + p.chest.rounding + p.abdomen.rounding,
                  p.shoulder_up - p.chest.rounding)
            << suit::name(t);
        EXPECT_LT(p.abdomen_joint_up + p.abdomen.rounding + p.pelvis.rounding, p.chest_joint_up)
            << suit::name(t);
    }
}

TEST(SuitProportionsTest, EveryTorsoRoundingIsBelowEachHalfSizeOfItsBuiltBlock) {
    for (suit::SuitType const t : k_suits) {
        for (BodyPart const& part : suitCoreBody(t)) {
            if (part.kind != BodyPartKind::k_chest && part.kind != BodyPartKind::k_abdomen &&
                part.kind != BodyPartKind::k_pelvis) {
                continue;
            }
            EXPECT_LE(0 * mm, part.rounding);
            EXPECT_LT(part.rounding, part.half_extents.right) << suit::name(t);
            EXPECT_LT(part.rounding, part.half_extents.forward) << suit::name(t);
            EXPECT_LT(part.rounding, part.half_extents.up) << suit::name(t);
            EXPECT_LT(part.rounding, part.taper_bottom_half_right) << suit::name(t);
        }
    }
}

// --- The stow floor ---

/// \brief A one-pair layout of `role` whose right twin's top lies at `top_up` (mm).
ThrusterLayout onePair(ThrusterLayout const& row, ThrusterRole role, MilliMeterI32 top_up) {
    ThrusterLayout layout = row;
    layout.pair_count = 1;
    layout.right[0] = {
        .role = role,
        .center = {.right = 100 * mm, .forward = -200 * mm, .up = top_up - row.pod_radius}};
    return layout;
}

TEST(DerivedStowFloorTest, IsThePackBottomWhenNoMainReachesAboveIt) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
        MilliMeterI32 const bottom = bodyLandmarks(p).backpack_bottom;
        ThrusterLayout const row = layoutOf(t);
        EXPECT_EQ(derivedStowFloor(p, onePair(row, ThrusterRole::k_main_lower, bottom)), bottom)
            << suit::name(t);
        EXPECT_EQ(derivedStowFloor(p, onePair(row, ThrusterRole::k_main_upper, bottom - (40 * mm))),
                  bottom)
            << suit::name(t);
    }
}

// Every shipped row's pack ends at its stow floor: nothing of the pack reaches below the stowed
// guns, and the stow floor is still the derived one.
TEST(DerivedStowFloorTest, EveryShippedPackBottomIsItsStowFloor) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        EXPECT_EQ(bodyLandmarks(g.body_proportions).backpack_bottom, g.stow_floor_up)
            << suit::name(t);
        EXPECT_EQ(g.stow_floor_up, derivedStowFloor(g.body_proportions, layoutOf(t)))
            << suit::name(t);
    }
}

TEST(DerivedStowFloorTest, IsTheTopOfTheHighestMainWhenThatIsHigher) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        MilliMeterI32 const top =
            land.backpack_bottom + ((land.backpack_top - land.backpack_bottom) / 2);
        for (ThrusterRole const role :
             {ThrusterRole::k_main_lower, ThrusterRole::k_main_upper,
              ThrusterRole::k_main_lower_outer, ThrusterRole::k_main_rear}) {
            ThrusterLayout layout = onePair(layoutOf(t), role, top);
            EXPECT_EQ(derivedStowFloor(p, layout), top) << suit::name(t);
            // A second, lower main does not lower it.
            layout.pair_count = 2;
            layout.right[1] = layout.right[0];
            layout.right[1].center.up -= 30 * mm;
            EXPECT_EQ(derivedStowFloor(p, layout), top) << suit::name(t);
        }
    }
}

TEST(DerivedStowFloorTest, ShoulderWaistAndFootTwinsNeverRaiseIt) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        MilliMeterI32 const high = land.backpack_top - (20 * mm);
        for (ThrusterRole const role : {ThrusterRole::k_shoulder, ThrusterRole::k_waist,
                                        ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner}) {
            EXPECT_EQ(derivedStowFloor(p, onePair(layoutOf(t), role, high)), land.backpack_bottom)
                << suit::name(t);
        }
    }
}

TEST(DerivedStowFloorTest, IsCappedBelowThePackTop) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        ThrusterLayout const layout =
            onePair(layoutOf(t), ThrusterRole::k_main_upper, land.backpack_top + (50 * mm));
        EXPECT_EQ(derivedStowFloor(p, layout), land.backpack_top - (1 * mm)) << suit::name(t);
    }
}

TEST(SuitStowFloorTest, EachRowsStowFloorIsDerivedFromItsBodyAndLayout) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometryInputs const& in = k_suit_geometry_inputs[toUnderlying(t)];
        EXPECT_EQ(suitGeometry(t).stow_floor_up, derivedStowFloor(in.body_proportions, layoutOf(t)))
            << suit::name(t);
    }
}

TEST(SuitThrusterTablesTest, EachRowIsTheDerivedOrbsAndSuitThrustersItsPrefix) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        ThrusterLayout const layout = derivedThrusterLayout(t, g.body_proportions);
        auto const& row = k_suit_thruster_tables[toUnderlying(t)];
        EXPECT_EQ(row, derivedThrusters(layout)) << suit::name(t);
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        ASSERT_EQ(thrusters.size(), 2 * static_cast<std::size_t>(suit::describe(t).thruster_count))
            << suit::name(t);
        EXPECT_EQ(thrusters.data(), row.data()) << suit::name(t);
        for (std::size_t i = thrusterEntries(layout); i < k_max_thrusters; ++i) {
            EXPECT_EQ(row[i], ThrusterGeometry{}) << suit::name(t) << " " << i;
        }
    }
}

TEST(ThrusterRowHoldsTest, HoldsOnEveryShippedSuit) {
    for (suit::SuitType const t : k_suits) {
        EXPECT_TRUE(detail::thrusterRowHolds(t)) << suit::name(t);
    }
}

TEST(PackHoldsTest, HoldsOnEveryRowAndRejectsABrokenPack) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        EXPECT_TRUE(detail::packHolds(g)) << suit::name(t);
        SuitGeometry flat = g;
        flat.body_proportions.backpack_bottom_half_right = 0 * mm;
        EXPECT_FALSE(detail::packHolds(flat)) << suit::name(t);
        SuitGeometry inverted = g;
        inverted.body_proportions.backpack_bottom_half_right =
            g.body_proportions.backpack_top_half_right;
        EXPECT_FALSE(detail::packHolds(inverted)) << suit::name(t);
    }
}

namespace placement {

long long mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }
long long ceilFive(long long x) { return x + ((5 - (((x % 5) + 5) % 5)) % 5); }
bool onFive(long long x) { return ((x % 5) + 5) % 5 == 0; }

// `K = R + R / 2 + k_thruster_exhaust_margin + k_thruster_layout_slack` as derivedThrusterLayout
// documents it.
long long kClearance() {
    MilliMeterI32 const r = k_thruster_pod_radius;
    return mmOf(r + (r / 2) + k_thruster_exhaust_margin + k_thruster_layout_slack);
}

std::optional<ThrusterPlacement> twinOf(ThrusterLayout const& layout, ThrusterRole role) {
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        if (layout.right[q].role == role) return layout.right[q];
    }
    return std::nullopt;
}

bool isFoot(ThrusterRole r) {
    return r == ThrusterRole::k_heel_outer || r == ThrusterRole::k_heel_inner;
}

}  // namespace placement

TEST(DerivedThrusterLayoutTest, TheRadiusAndRolesAreThoseOfThrusterRoles) {
    for (suit::SuitType const t : k_suits) {
        ThrusterLayout const layout = layoutOf(t);
        auto const [roles, count] = thrusterRoles(t);
        EXPECT_EQ(layout.pod_radius, k_thruster_pod_radius) << suit::name(t);
        ASSERT_EQ(std::size_t{layout.pair_count}, count) << suit::name(t);
        EXPECT_EQ(count, static_cast<std::size_t>(suit::describe(t).thruster_count))
            << suit::name(t);
        for (std::size_t q = 0; q < count; ++q) {
            EXPECT_EQ(layout.right[q].role, roles[q]) << suit::name(t) << " " << q;
        }
    }
}

// The grid the doc promises for the mains, waist and shoulder: right and forward on 5 mm; up on
// 5 mm from the belt (mains, waist) or absolutely (shoulder). Heel orbs follow the foot box.
TEST(DerivedThrusterLayoutTest, EveryCentreLiesOnTheDocumentedFiveMillimetreGrid) {
    using placement::mmOf;
    using placement::onFive;
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
        ThrusterLayout const layout = layoutOf(t);
        for (std::size_t q = 0; q < layout.pair_count; ++q) {
            ThrusterPlacement const& twin = layout.right[q];
            FrameOffsetMm const& c = twin.center;
            std::string const what = std::string{suit::name(t)} + " pair " + std::to_string(q);
            if (placement::isFoot(twin.role)) continue;
            EXPECT_TRUE(onFive(mmOf(c.forward))) << what;
            if (twin.role == ThrusterRole::k_shoulder) {
                EXPECT_TRUE(onFive(mmOf(c.right))) << what;
                EXPECT_TRUE(onFive(mmOf(c.up))) << what;
            } else {
                EXPECT_TRUE(onFive(mmOf(c.right))) << what;
                EXPECT_TRUE(onFive(mmOf(c.up - p.abdomen_joint_up))) << what;
            }
        }
    }
}

TEST(DerivedThrusterLayoutTest, EveryRightTwinIsOutboardAndInsideTheCapsule) {
    for (suit::SuitType const t : k_suits) {
        ThrusterLayout const layout = layoutOf(t);
        for (std::size_t q = 0; q < layout.pair_count; ++q) {
            MilliMeterI32 const right = layout.right[q].center.right;
            EXPECT_GT(right, 0 * mm) << suit::name(t) << " " << q;
            EXPECT_LE(right + layout.pod_radius, suit::describe(t).radius)
                << suit::name(t) << " " << q;
        }
    }
}

TEST(DerivedThrusterLayoutTest, TheUpperMainIsItsBaseTwinRaisedAndMovedOutByTheRoundedClearance) {
    long long const step = placement::ceilFive(placement::kClearance());
    for (suit::SuitType const t : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ThrusterLayout const layout = layoutOf(t);
        std::optional<ThrusterPlacement> const upper =
            placement::twinOf(layout, ThrusterRole::k_main_upper);
        std::optional<ThrusterPlacement> base =
            placement::twinOf(layout, ThrusterRole::k_main_lower_outer);
        if (!base) base = placement::twinOf(layout, ThrusterRole::k_main_lower);
        ASSERT_TRUE(upper.has_value()) << suit::name(t);
        ASSERT_TRUE(base.has_value()) << suit::name(t);
        EXPECT_EQ(placement::mmOf(upper->center.right - base->center.right), step) << suit::name(t);
        EXPECT_EQ(upper->center.forward, base->center.forward) << suit::name(t);
        EXPECT_EQ(placement::mmOf(upper->center.up - base->center.up), step) << suit::name(t);
    }
}

TEST(DerivedThrusterLayoutTest,
     TheWaistSitsTheDropAndTwoRadiiAboveTheHighestMainAndClearsTheUpper) {
    ThrusterLayout const layout = layoutOf(suit::SuitType::k_heavy);
    std::optional<ThrusterPlacement> const waist = placement::twinOf(layout, ThrusterRole::k_waist);
    std::optional<ThrusterPlacement> const upper =
        placement::twinOf(layout, ThrusterRole::k_main_upper);
    ASSERT_TRUE(waist.has_value());
    ASSERT_TRUE(upper.has_value());
    MilliMeterI32 main_top = -10000 * mm;
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        ThrusterRole const r = layout.right[q].role;
        if (r == ThrusterRole::k_main_lower || r == ThrusterRole::k_main_upper ||
            r == ThrusterRole::k_main_lower_outer || r == ThrusterRole::k_main_rear) {
            main_top = std::max(main_top, layout.right[q].center.up);
        }
    }
    EXPECT_EQ(waist->center.up,
              main_top + mainThrusterDrop(suit::SuitType::k_heavy) + (2 * layout.pod_radius));
    EXPECT_GE(placement::mmOf(waist->center.right - upper->center.right), placement::kClearance());
    EXPECT_LE(waist->center.forward, 0 * mm);
}

// On a suit with a waist twin the shoulder twin sits at least `K` further out than it, on the 5 mm
// grid, and the derived orbs keep the shoulder pair mirrored.
TEST(DerivedThrusterLayoutTest, TheShoulderSitsAtLeastTheClearanceOutboardOfTheWaist) {
    using placement::mmOf;
    std::size_t with_waist = 0;
    for (suit::SuitType const t : k_suits) {
        ThrusterLayout const layout = layoutOf(t);
        std::optional<ThrusterPlacement> const shoulder =
            placement::twinOf(layout, ThrusterRole::k_shoulder);
        ASSERT_TRUE(shoulder.has_value()) << suit::name(t);
        EXPECT_TRUE(placement::onFive(mmOf(shoulder->center.right))) << suit::name(t);
        std::optional<ThrusterPlacement> const waist =
            placement::twinOf(layout, ThrusterRole::k_waist);
        if (waist) {
            ++with_waist;
            EXPECT_GE(mmOf(shoulder->center.right) - mmOf(waist->center.right),
                      placement::kClearance())
                << suit::name(t);
        }
        std::array<ThrusterGeometry, k_max_thrusters> const orbs = derivedThrusters(layout);
        for (std::size_t q = 0; q < layout.pair_count; ++q) {
            if (layout.right[q].role != ThrusterRole::k_shoulder) continue;
            EXPECT_EQ(orbs[2 * q].center, mirroredAcrossRight(orbs[(2 * q) + 1].center))
                << suit::name(t);
            EXPECT_EQ(orbs[(2 * q) + 1].center, shoulder->center) << suit::name(t);
        }
    }
    EXPECT_GT(with_waist, 0U) << "a shipped suit carries a waist twin";
}

// Every heel twin sits at the core foot box's rear-bottom corner on its side moved by
// `heelThrusterOffset`: the outer one outside the foot's axis, the inner one inside it.
TEST(DerivedThrusterLayoutTest, HeelOrbsSitAtTheFootBoxRearBottomCornerMovedByTheOffset) {
    int heels = 0;
    for (suit::SuitType const t : k_suits) {
        ThrusterLayout const layout = layoutOf(t);
        BodyProportions const& p = k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
        HeelThrusterOffset const o = heelThrusterOffset(t);
        MilliMeterI32 const side = p.foot_half.right + o.outset;
        for (ThrusterRole const role : {ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner}) {
            std::optional<ThrusterPlacement> const heel = placement::twinOf(layout, role);
            if (!heel) continue;
            ++heels;
            MilliMeterI32 const right = role == ThrusterRole::k_heel_outer
                                            ? p.hip_half_width + side
                                            : p.hip_half_width - side;
            EXPECT_EQ(heel->center.right, right) << suit::name(t);
            EXPECT_EQ(heel->center.forward, p.foot_forward - p.foot_half.forward - o.setback)
                << suit::name(t);
            EXPECT_EQ(heel->center.up, p.inflation + o.lift) << suit::name(t);
            EXPECT_GT(heel->center.right, 0 * mm) << suit::name(t);
        }
    }
    EXPECT_GT(heels, 0);
}

// The light carries no heel orb; the medium an outer one; the heavy an outer and an inner one.
TEST(DerivedThrusterLayoutTest, FootOrbsAreAbsentOnTheLightAloneOnTheMediumAPairOnTheHeavy) {
    auto const has = [](suit::SuitType t, ThrusterRole role) {
        return placement::twinOf(layoutOf(t), role).has_value();
    };
    EXPECT_FALSE(has(suit::SuitType::k_light, ThrusterRole::k_heel_outer));
    EXPECT_FALSE(has(suit::SuitType::k_light, ThrusterRole::k_heel_inner));
    EXPECT_TRUE(has(suit::SuitType::k_medium, ThrusterRole::k_heel_outer));
    EXPECT_FALSE(has(suit::SuitType::k_medium, ThrusterRole::k_heel_inner));
    EXPECT_TRUE(has(suit::SuitType::k_heavy, ThrusterRole::k_heel_outer));
    EXPECT_TRUE(has(suit::SuitType::k_heavy, ThrusterRole::k_heel_inner));
}

TEST(IsHeelThrusterTest, IsTrueExactlyForTheTwoHeelRoles) {
    int heels = 0;
    for (int r = 0; r <= static_cast<int>(ThrusterRole::k_heel_inner); ++r) {
        auto const role = static_cast<ThrusterRole>(r);
        bool const heel = role == ThrusterRole::k_heel_outer || role == ThrusterRole::k_heel_inner;
        EXPECT_EQ(isHeelThruster(role), heel) << r;
        heels += heel ? 1 : 0;
    }
    EXPECT_EQ(heels, 2);
    static_assert(isHeelThruster(ThrusterRole::k_heel_outer));
    static_assert(!isHeelThruster(ThrusterRole::k_main_lower));
}

TEST(HeelThrusterOffsetTest, EveryComponentIsNonNegativeOnTheSuitsWithHeelOrbs) {
    for (suit::SuitType const t : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        HeelThrusterOffset const o = heelThrusterOffset(t);
        EXPECT_GE(o.setback, 0 * mm) << suit::name(t);
        EXPECT_GE(o.outset, 0 * mm) << suit::name(t);
        EXPECT_GE(o.lift, 0 * mm) << suit::name(t);
    }
}

// The heavy's inner heel orb lies closer to the mid-plane than its outer one, on both sides.
TEST(DerivedThrusterLayoutTest, TheHeavysInnerHeelOrbIsCloserToTheMidPlaneThanItsOuterOne) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit::SuitType::k_heavy);
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        std::optional<MilliMeterI32> outer;
        std::optional<MilliMeterI32> inner;
        for (ThrusterGeometry const& pod : pods) {
            if (pod.side != side) continue;
            MilliMeterI32 const r =
                pod.center.right < 0 * mm ? -pod.center.right : pod.center.right;
            if (pod.role == ThrusterRole::k_heel_outer) outer = r;
            if (pod.role == ThrusterRole::k_heel_inner) inner = r;
        }
        ASSERT_TRUE(outer.has_value() && inner.has_value());
        EXPECT_LT(*inner, *outer);
    }
}

// `d`, the inner bottom main's `right`, is the smallest multiple of 5 with `2 d² >= K²`; the outer
// one sits at `3 d`.
TEST(DerivedThrusterLayoutTest, TheInnerMainsRightIsTheSmallestFiveStepWithTwoDSquaredAtLeastK) {
    long long const k = placement::kClearance();
    for (suit::SuitType const t : k_suits) {
        ThrusterLayout const layout = layoutOf(t);
        std::optional<ThrusterPlacement> const inner =
            placement::twinOf(layout, ThrusterRole::k_main_lower);
        ASSERT_TRUE(inner.has_value()) << suit::name(t);
        long long const d = placement::mmOf(inner->center.right);
        EXPECT_TRUE(placement::onFive(d)) << suit::name(t);
        EXPECT_GE(2 * d * d, k * k) << suit::name(t);
        EXPECT_LT(2 * (d - 5) * (d - 5), k * k) << suit::name(t);
        std::optional<ThrusterPlacement> const outer =
            placement::twinOf(layout, ThrusterRole::k_main_lower_outer);
        if (outer) EXPECT_EQ(placement::mmOf(outer->center.right), 3 * d) << suit::name(t);
    }
}

TEST(DerivedThrusterLayoutTest, TheTwoBottomRowPairsLieOnOneHorizontalLine) {
    ThrusterLayout const layout = layoutOf(suit::SuitType::k_heavy);
    std::optional<ThrusterPlacement> const inner =
        placement::twinOf(layout, ThrusterRole::k_main_lower);
    std::optional<ThrusterPlacement> const outer =
        placement::twinOf(layout, ThrusterRole::k_main_lower_outer);
    ASSERT_TRUE(inner.has_value());
    ASSERT_TRUE(outer.has_value());
    EXPECT_EQ(inner->center.up, outer->center.up);
    EXPECT_EQ(inner->center.forward, outer->center.forward);
    EXPECT_LT(inner->center.right, outer->center.right);
}

// The heavy rear pair: midway in `right`, `h = ⌈3R/2⌉₅` above and `b` behind the bottom row, `b`
// the smallest multiple of 5 with `b >= d` and `(b - d)² >= 2 (K² - h²)`.
TEST(DerivedThrusterLayoutTest, TheRearPairSitsMidwayBehindAndAboveTheBottomRowByTheLeastB) {
    using placement::mmOf;
    ThrusterLayout const layout = layoutOf(suit::SuitType::k_heavy);
    std::optional<ThrusterPlacement> const inner =
        placement::twinOf(layout, ThrusterRole::k_main_lower);
    std::optional<ThrusterPlacement> const outer =
        placement::twinOf(layout, ThrusterRole::k_main_lower_outer);
    std::optional<ThrusterPlacement> const rear =
        placement::twinOf(layout, ThrusterRole::k_main_rear);
    ASSERT_TRUE(inner.has_value());
    ASSERT_TRUE(outer.has_value());
    ASSERT_TRUE(rear.has_value());
    long long const k = placement::kClearance();
    long long const h = placement::ceilFive(((3 * mmOf(layout.pod_radius)) + 1) / 2);
    long long const d = mmOf(inner->center.right);
    EXPECT_EQ(2 * mmOf(rear->center.right), mmOf(inner->center.right + outer->center.right));
    EXPECT_EQ(mmOf(rear->center.up - inner->center.up), h);
    long long const b = mmOf(inner->center.forward - rear->center.forward);
    EXPECT_GT(b, 0);
    EXPECT_TRUE(placement::onFive(b));
    long long const need = 2 * ((k * k) - (h * h));
    EXPECT_GE(b, d);
    EXPECT_GE((b - d) * (b - d), need);
    bool const smaller_holds = (b - 5 >= d) && ((b - 5 - d) * (b - 5 - d) >= need);
    EXPECT_FALSE(smaller_holds);
}

// The shoulder's `forward = s0 - k_shoulder_thruster_setback` and the heavy waist's `forward = s0`,
// `s0 = -min(chest.half_forward + inflation / 2, q)`, `q` the largest multiple of 5 with `q² +
// right² <= (describe(type).radius - R)²` (`right` the shoulder's).
TEST(DerivedThrusterLayoutTest, TheShoulderSitsTheSetbackBehindTheCapsuleDepthAndTheWaistOnIt) {
    using placement::mmOf;
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
        ThrusterLayout const layout = layoutOf(t);
        std::optional<ThrusterPlacement> const shoulder =
            placement::twinOf(layout, ThrusterRole::k_shoulder);
        ASSERT_TRUE(shoulder.has_value()) << suit::name(t);
        long long const right = mmOf(shoulder->center.right);
        long long const cap = mmOf(suit::describe(t).radius - layout.pod_radius);
        long long q = 0;
        while (((q + 5) * (q + 5)) + (right * right) <= cap * cap) q += 5;
        long long const back = mmOf(p.chest.half_forward) + mmOf(p.inflation / 2);
        long long const s0 = -std::min(back, q);
        EXPECT_EQ(mmOf(shoulder->center.forward), s0 - mmOf(k_shoulder_thruster_setback))
            << suit::name(t);
        std::optional<ThrusterPlacement> const waist =
            placement::twinOf(layout, ThrusterRole::k_waist);
        if (waist) EXPECT_EQ(mmOf(waist->center.forward), s0) << suit::name(t);
    }
}

// --- the body-flow proportion clauses ---

TEST(SuitProportionsTest, P1TheTorsoThinsDownwardInDepthWithTheTwoSeamEqualities) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_GE(p.chest.half_forward, p.chest.bottom_half_forward) << suit::name(t);
        EXPECT_EQ(p.chest.bottom_half_forward, p.abdomen.half_forward) << suit::name(t);
        EXPECT_GE(p.abdomen.half_forward, p.abdomen.bottom_half_forward) << suit::name(t);
        EXPECT_EQ(p.abdomen.bottom_half_forward, p.pelvis.half_forward) << suit::name(t);
        EXPECT_GE(p.pelvis.half_forward, p.pelvis.bottom_half_forward) << suit::name(t);
        EXPECT_GT(p.pelvis.bottom_half_forward, 0 * mm) << suit::name(t);
    }
}

// Whether `size` is at most a block's half size at height `up` on its span `lo .. hi`, `top` at
// `hi` and `bottom` at `lo` (0: `top`), linear between (a cross product).
bool fitsInside(MilliMeterI32 size, MilliMeterI32 top, MilliMeterI32 bottom, MilliMeterI32 lo,
                MilliMeterI32 hi, MilliMeterI32 up) {
    MilliMeterI32 const b = bottom > 0 * mm ? bottom : top;
    double const span = mmOf(hi - lo);
    return mmOf(size) * span <= (mmOf(b) * span) + (mmOf(top - b) * mmOf(up - lo));
}

TEST(SuitProportionsTest, P3EachLowerTopFaceFitsInsideTheUpperBlockAtThatHeight) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        MilliMeterI32 const abdomen_top = p.chest_joint_up + p.chest.rounding + p.abdomen.rounding;
        MilliMeterI32 const pelvis_top =
            p.abdomen_joint_up + p.abdomen.rounding + p.pelvis.rounding;
        EXPECT_TRUE(fitsInside(p.abdomen.top_half_right, p.chest.top_half_right,
                               p.chest.bottom_half_right, p.chest_joint_up, p.shoulder_up,
                               abdomen_top))
            << suit::name(t);
        EXPECT_TRUE(fitsInside(p.abdomen.half_forward, p.chest.half_forward,
                               p.chest.bottom_half_forward, p.chest_joint_up, p.shoulder_up,
                               abdomen_top))
            << suit::name(t);
        EXPECT_TRUE(fitsInside(p.pelvis.top_half_right, p.abdomen.top_half_right,
                               p.abdomen.bottom_half_right, p.abdomen_joint_up, abdomen_top,
                               pelvis_top))
            << suit::name(t);
        EXPECT_TRUE(fitsInside(p.pelvis.half_forward, p.abdomen.half_forward,
                               p.abdomen.bottom_half_forward, p.abdomen_joint_up, abdomen_top,
                               pelvis_top))
            << suit::name(t);
    }
}

TEST(SuitProportionsTest, P5TheBlockDepthsLieOnTheSideProfileLineAndThePelvisMeetsTheThighs) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_EQ(p.chest.bottom_half_forward,
                  torsoHalfForwardAt(p, p.chest_joint_up + p.chest.rounding))
            << suit::name(t);
        EXPECT_EQ(p.abdomen.bottom_half_forward,
                  torsoHalfForwardAt(p, p.abdomen_joint_up + p.abdomen.rounding))
            << suit::name(t);
        EXPECT_EQ(p.pelvis.bottom_half_forward, p.thigh_radius.start) << suit::name(t);
        EXPECT_EQ(torsoHalfForwardAt(p, p.shoulder_up), p.chest.half_forward) << suit::name(t);
        EXPECT_EQ(torsoHalfForwardAt(p, p.crotch_up), p.pelvis.bottom_half_forward)
            << suit::name(t);
    }
}

TEST(SuitProportionsTest, P6TheHipBallIsSixMmInsideTheThighStart) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_EQ(p.hip_joint_radius, p.thigh_radius.start - 6 * mm) << suit::name(t);
    }
}

TEST(SuitProportionsTest, P7TheKneeBallIsTheWidestCapsuleEndPlus6Mm) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_EQ(p.knee_joint_radius, std::max(p.thigh_radius.end, p.shin_radius.start) + 6 * mm)
            << suit::name(t);
    }
}

TEST(SuitProportionsTest, P8TheHeavyHasTheStoutestLegsForItsChest) {
    BodyProportions const& l = suitGeometry(suit::SuitType::k_light).body_proportions;
    BodyProportions const& m = suitGeometry(suit::SuitType::k_medium).body_proportions;
    BodyProportions const& h = suitGeometry(suit::SuitType::k_heavy).body_proportions;
    EXPECT_TRUE(ratioLess(l.thigh_radius.end, l.chest.top_half_right, h.thigh_radius.end,
                          h.chest.top_half_right));
    EXPECT_TRUE(ratioLess(m.thigh_radius.end, m.chest.top_half_right, h.thigh_radius.end,
                          h.chest.top_half_right));
}

TEST(SuitProportionsTest, EveryTorsoRoundingIsBelowItsBottomHalfDepth) {
    for (suit::SuitType const t : k_suits) {
        for (BodyPart const& part : suitCoreBody(t)) {
            if (part.kind != BodyPartKind::k_chest && part.kind != BodyPartKind::k_abdomen &&
                part.kind != BodyPartKind::k_pelvis) {
                continue;
            }
            EXPECT_LT(part.rounding, part.taper_bottom_half_forward) << suit::name(t);
        }
    }
}

// --- the hand-over anchor ---

// --- The simple pass: arm hang, thruster drop, stow seat ---

TEST(UtilityArmGeometryTest, TheLightHangsStraightBackThenDownAndTheMediumAndHeavyStraightBack) {
    for (suit::SuitType const t : k_suits) {
        ArmHang const& hang = suitGeometry(t).arm.hang;
        EXPECT_EQ(hang.segment1_back, 90 * deg) << suit::name(t);
        DegreeI32 const expected_segment2 = t == suit::SuitType::k_light ? 180 * deg : 90 * deg;
        EXPECT_EQ(hang.segment2_back, expected_segment2) << suit::name(t);
    }
}

TEST(SuitCarriersTest, TheHeavysLargeArmHasTheWeaponSegmentLength) {
    CarrierArmGeometry const& large = suitGeometry(suit::SuitType::k_heavy).carriers.large_arm;
    ASSERT_GT(large.segment_count, 0);
    EXPECT_EQ(large.segment_length, k_utility_arm_weapon_segment_length);
}

TEST(MainThrusterDropTest, IsTwoThreeAndFourPodRadiiFromLightToHeavy) {
    MilliMeterI32 const r = k_thruster_pod_radius;
    EXPECT_EQ(mainThrusterDrop(suit::SuitType::k_light), 2 * r);
    EXPECT_EQ(mainThrusterDrop(suit::SuitType::k_medium), 3 * r);
    EXPECT_EQ(mainThrusterDrop(suit::SuitType::k_heavy), 4 * r);
}

TEST(MainThrusterDropTest, GrowsFromLightToHeavyInPositiveHalfDiameterSteps) {
    MilliMeterI32 const r = k_thruster_pod_radius;
    for (std::size_t i = 0; i < k_suits.size(); ++i) {
        MilliMeterI32 const d = mainThrusterDrop(k_suits[i]);
        EXPECT_GT(d, 0 * mm) << suit::name(k_suits[i]);
        EXPECT_EQ(d.numerical_value_in(mm) % (r / 2).numerical_value_in(mm), 0)
            << suit::name(k_suits[i]);
        if (i > 0) EXPECT_LT(mainThrusterDrop(k_suits[i - 1]), d) << suit::name(k_suits[i]);
    }
}

TEST(ShoulderThrusterSetbackTest, IsOneOrbDiameter) {
    EXPECT_EQ(k_shoulder_thruster_setback, 2 * k_thruster_pod_radius);
}

MilliMeterI32 stowSeatOf(BodyProportions const& p) {
    return -(torsoHalfForwardAt(p, p.yoke_bottom_up) + (p.inflation / 2));
}

TEST(BodyLandmarksTest, TheStowSeatIsTheDrawnBackAtThePacksTopOnEveryRow) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        EXPECT_EQ(land.stow_seat, stowSeatOf(p)) << suit::name(t);
        EXPECT_LT(land.backpack_rear, land.stow_seat) << suit::name(t);
        EXPECT_TRUE(stowSeatInFrontOfPackRear(p)) << suit::name(t);
    }
}

// The pack's top moved across the side-profile line's ramp `[u0, u1]`: the seat follows
// `torsoHalfForwardAt`, constant below `u0` and above `u1`.
TEST(BodyLandmarksTest, TheStowSeatFollowsTheSideProfileLineAndItsClampOnAHandMadeBody) {
    BodyProportions p = suitGeometry(suit::SuitType::k_medium).body_proportions;
    MilliMeterI32 const u0 = p.crotch_up + p.pelvis.rounding;
    MilliMeterI32 const u1 = p.shoulder_up - p.chest.rounding;
    ASSERT_LT(u0, u1);
    auto const seat_at = [&p](MilliMeterI32 up) {
        p.yoke_bottom_up = up;
        BodyLandmarks const land = bodyLandmarks(p);
        EXPECT_EQ(land.stow_seat, stowSeatOf(p)) << up.numerical_value_in(mm);
        return land.stow_seat;
    };
    MilliMeterI32 const mid = u0 + ((u1 - u0) / 2);
    EXPECT_EQ(seat_at(u0 - 100 * mm), seat_at(u0));
    EXPECT_EQ(seat_at(u1 + 100 * mm), seat_at(u1));
    EXPECT_EQ(seat_at(mid), stowSeatOf(p));
    p.inflation = p.inflation + 7 * mm;
    MilliMeterI32 const inflated = seat_at(mid);
    p.inflation = p.inflation - 7 * mm;
    EXPECT_EQ(seat_at(mid) - inflated, (p.inflation + 7 * mm) / 2 - p.inflation / 2);
}

// --- chestShellFits ---

TEST(ChestShellFitsTest, HoldsForEveryShippedSuit) {
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_TRUE(chestShellFits(t)) << static_cast<int>(t);
    }
}

TEST(ChestShellFitsTest, TheHeavysShellFitsAtItsLayerAndNotWithALayerThickerThanTheRoom) {
    ASSERT_TRUE(armorLayout(suit::SuitType::k_heavy).chest_shell);
    MilliMeterI32 const t = armorLayout(suit::SuitType::k_heavy).plate_thickness;
    MilliMeterI32 const inflation =
        suitGeometry(suit::SuitType::k_heavy).body_proportions.inflation;
    EXPECT_TRUE(detail::chestShellFitsIn(t, k_chest_shell_layer, inflation));
    // A layer as thick as the whole envelope cannot fit two of them plus the gaps.
    EXPECT_FALSE(detail::chestShellFitsIn(t, inflation, inflation));
}

TEST(ChestShellFitsTest, TheBoundIsInclusiveAndEachTermCounts) {
    MilliMeterI32 const t = 5 * mm;
    MilliMeterI32 const layer = 2 * mm;
    MilliMeterI32 const exact =
        k_plate_seat_gap + (4 * t) + k_shell_gap + k_shell_layer_gap + (2 * layer);
    EXPECT_TRUE(detail::chestShellFitsIn(t, layer, exact));
    EXPECT_FALSE(detail::chestShellFitsIn(t, layer, exact - 1 * mm));
    EXPECT_FALSE(detail::chestShellFitsIn(t + 1 * mm, layer, exact));
    EXPECT_FALSE(detail::chestShellFitsIn(t, layer + 1 * mm, exact));
}

// --- shoulderShellFits ---

TEST(ShoulderShellFitsTest, HoldsForEveryShippedSuit) {
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_TRUE(shoulderShellFits(t)) << static_cast<int>(t);
    }
}

TEST(ShoulderShellFitsTest, EqualsTheDocumentedBoundOnEveryShippedSuit) {
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ArmorLayout const a = armorLayout(t);
        bool const bound =
            k_plate_seat_gap + (5 * a.plate_thickness) + k_shell_gap + k_shell_layer_gap <=
            suitGeometry(t).body_proportions.inflation;
        EXPECT_EQ(shoulderShellFits(t), !a.shoulder_shell || bound) << static_cast<int>(t);
    }
}

}  // namespace
}  // namespace unbound
