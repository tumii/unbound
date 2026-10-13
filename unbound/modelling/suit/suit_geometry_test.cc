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
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/thruster.hpp"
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
                  suitGeometry(suit::SuitType::k_heavy).thruster_entries,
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

TEST(FiringOffsetTest, EqualsTheRowsFiringEntryForEveryMount) {
    for (suit::SuitType const t : k_suits) {
        for (FiringMount const m :
             {FiringMount::k_hand, FiringMount::k_left_shoulder, FiringMount::k_right_shoulder,
              FiringMount::k_throw, FiringMount::k_sidearm}) {
            EXPECT_EQ(firingOffset(t, m), suitGeometry(t).firing[toUnderlying(m)]) << suit::name(t);
        }
    }
}

TEST(FiringOffsetTest, HandAndShouldersSitInFrontWithinTheCapsuleRadius) {
    for (suit::SuitType const t : k_suits) {
        MilliMeterI32 const radius = suit::describe(t).radius;
        FrameOffsetMm const hand = firingOffset(t, FiringMount::k_hand);
        FrameOffsetMm const left = firingOffset(t, FiringMount::k_left_shoulder);
        FrameOffsetMm const right = firingOffset(t, FiringMount::k_right_shoulder);
        EXPECT_GT(hand.right, 0 * mm) << suit::name(t);
        EXPECT_LT(hand.up, 0 * mm) << suit::name(t);
        EXPECT_GT(hand.forward, 0 * mm) << suit::name(t);
        EXPECT_GT(left.up, 0 * mm) << suit::name(t);
        EXPECT_GT(left.forward, 0 * mm) << suit::name(t);
        EXPECT_GT(right.up, 0 * mm) << suit::name(t);
        EXPECT_GT(right.forward, 0 * mm) << suit::name(t);
        EXPECT_LT(absMm(hand.right), radius) << suit::name(t);
        EXPECT_LT(absMm(left.right), radius) << suit::name(t);
        EXPECT_LT(absMm(right.right), radius) << suit::name(t);
        EXPECT_GT(firingOffset(t, FiringMount::k_throw).right, 0 * mm) << suit::name(t);
    }
}

TEST(FiringOffsetTest, HandAndRightShoulderMagnitudesDoNotShrinkFromLightToHeavy) {
    for (std::size_t i = 1; i < k_suits.size(); ++i) {
        for (FiringMount const m : {FiringMount::k_hand, FiringMount::k_right_shoulder}) {
            FrameOffsetMm const a = firingOffset(k_suits[i - 1], m);
            FrameOffsetMm const b = firingOffset(k_suits[i], m);
            EXPECT_LE(absMm(a.right), absMm(b.right)) << i;
            EXPECT_LE(absMm(a.forward), absMm(b.forward)) << i;
            EXPECT_LE(absMm(a.up), absMm(b.up)) << i;
        }
    }
}

TEST(FiringMountTest, MapsEveryCategoryAndNeverReturnsThrow) {
    using C = weapon::WeaponCategoryType;
    EXPECT_EQ(firingMount(C::k_side_arm), FiringMount::k_sidearm);
    EXPECT_EQ(firingMount(C::k_small), FiringMount::k_hand);
    EXPECT_EQ(firingMount(C::k_medium), FiringMount::k_hand);
    EXPECT_EQ(firingMount(C::k_large), FiringMount::k_left_shoulder);
    EXPECT_EQ(firingMount(C::k_arm), FiringMount::k_right_shoulder);
    EXPECT_EQ(firingMount(C::k_melee), FiringMount::k_hand);
    EXPECT_EQ(firingMount(C::k_none), FiringMount::k_hand);
    EXPECT_EQ(firingMount(C::k_count), FiringMount::k_hand);
    for (std::size_t i = 0; i <= toUnderlying(C::k_count); ++i) {
        EXPECT_NE(firingMount(static_cast<C>(i)), FiringMount::k_throw) << i;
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

// The foot orbs: each ball's bottom within 5 mm of the ankle; the heavy's outer one level with the
// rear one and outward of it.
TEST(SuitAttachmentTest, FootOrbsSitAtTheAnkleTheOuterLevelWithAndOutwardOfTheRear) {
    for (suit::SuitType const t : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        std::size_t const rear_index = rightTwinOf(t, ThrusterRole::k_foot_rear);
        ASSERT_LT(rear_index, k_max_thrusters) << suit::name(t);
        ThrusterGeometry const& rear = suitThrusters(t)[rear_index];
        EXPECT_LE(absMm(rear.center.up - rear.radius - p.ankle_up), 5 * mm) << suit::name(t);
        EXPECT_LT(rear.center.forward, 0 * mm) << suit::name(t);
        std::size_t const outer_index = rightTwinOf(t, ThrusterRole::k_foot_outer);
        if (outer_index == k_max_thrusters) continue;
        ThrusterGeometry const& outer = suitThrusters(t)[outer_index];
        EXPECT_EQ(outer.center.up, rear.center.up) << suit::name(t);
        EXPECT_GT(outer.center.right, rear.center.right) << suit::name(t);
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
        {.role = ThrusterRole::k_foot_rear,
         .center = {.right = 180 * mm, .forward = -120 * mm, .up = 100 * mm}},
    }},
    .pair_count = 3};

TEST(MakeSuitGeometryTest, TheThrustersAreTheDerivedLayoutsOrbs) {
    SuitGeometry const& light = suitGeometry(suit::SuitType::k_light);
    SuitGeometryInputs const in{
        .type = light.type,
        .body_proportions = light.body_proportions,
        .firing = light.firing,
        .arm_root = {.right = 0 * mm, .forward = -150 * mm, .up = 1500 * mm}};
    SuitGeometry const made = makeSuitGeometry(in);
    ThrusterLayout const layout = derivedThrusterLayout(in.type, in.body_proportions);
    EXPECT_EQ(made.thruster_entries, thrusterEntries(layout));
    EXPECT_EQ(made.thrusters, derivedThrusters(layout));
    EXPECT_EQ(made.body, buildBody(in.body_proportions));
    EXPECT_EQ(made.core_body, buildCoreBody(in.body_proportions));
    EXPECT_EQ(made.eye_height, in.body_proportions.eye_up);
    EXPECT_EQ(made.arm.root, in.arm_root);
}

// -- Carrier arms and rests ------------------------

using Category = weapon::WeaponCategoryType;
constexpr CarrierPairLayout k_any_small{.root_up = 1250 * mm,
                                        .root_forward = -200 * mm,
                                        .segment_count = 4,
                                        .segment_length = 230 * mm,
                                        .rest_standoff = 3,
                                        .key_standoff = 17};
constexpr CarrierPairLayout k_any_medium{.root_up = 1600 * mm,
                                         .root_forward = -210 * mm,
                                         .segment_count = 3,
                                         .segment_length = 290 * mm,
                                         .rest_standoff = 0,
                                         .key_standoff = 23};
constexpr FrameOffsetMm k_any_arm_root{.right = 150 * mm, .forward = -210 * mm, .up = 1700 * mm};
constexpr MilliMeterI32 k_any_l = 260 * mm;

TEST(DerivedCarrierArmsTest, PresenceFollowsEachCapacityClassIndependently) {
    BodyProportions const& p = suitGeometry(suit::SuitType::k_heavy).body_proportions;
    for (U8 small = 0; small <= 1; ++small) {
        for (U8 medium = 0; medium <= 1; ++medium) {
            for (U8 large = 0; large <= 1; ++large) {
                suit::WeaponCapacity const capacity{
                    .sidearm = 1, .small = small, .medium = medium, .large = large};
                CarrierArms const arms = derivedCarrierArms(p, capacity, k_any_small, k_any_medium,
                                                            k_any_arm_root, k_any_l);
                if (small == 0) EXPECT_EQ(arms.small_pair, CarrierArmGeometry{});
                if (medium == 0) EXPECT_EQ(arms.medium_pair, CarrierArmGeometry{});
                if (small > 0) EXPECT_EQ(arms.small_pair.segment_count, k_any_small.segment_count);
                if (medium > 0) {
                    EXPECT_EQ(arms.medium_pair.segment_count, k_any_medium.segment_count);
                }
                if (large == 0) {
                    EXPECT_EQ(arms.large_arm.segment_count, 0);
                    EXPECT_EQ(arms.large_arm.segment_length, 0 * mm);
                    EXPECT_EQ(arms.large_arm.segment_radius, 0 * mm);
                } else {
                    EXPECT_EQ(arms.large_arm.segment_count, k_carrier_large_segment_count);
                    EXPECT_EQ(arms.large_arm.segment_length, k_any_l);
                }
                EXPECT_EQ(arms.large_arm.root, mirroredAcrossRight(k_any_arm_root))
                    << "the large arm keeps its root";
            }
        }
    }
}

TEST(DerivedCarrierArmsTest, PairsTakeTheirLayoutOnThePacksSideEdgeAndTheirLinkSection) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        CarrierArms const arms =
            derivedCarrierArms(p, {.sidearm = 1, .small = 1, .medium = 1, .large = 1}, k_any_small,
                               k_any_medium, k_any_arm_root, k_any_l);
        for (auto const& [pair, layout, link] :
             {std::tuple{arms.small_pair, k_any_small, k_small_pair_link},
              std::tuple{arms.medium_pair, k_any_medium, k_medium_pair_link}}) {
            EXPECT_EQ(pair.root.right, backpackHalfRightAt(p, layout.root_up)) << suit::name(t);
            EXPECT_EQ(pair.root.up, layout.root_up) << suit::name(t);
            EXPECT_EQ(pair.root.forward, layout.root_forward) << suit::name(t);
            EXPECT_EQ(pair.segment_count, layout.segment_count) << suit::name(t);
            EXPECT_EQ(pair.segment_length, layout.segment_length) << suit::name(t);
            EXPECT_EQ(pair.segment_radius, link.width / 2) << suit::name(t);
            EXPECT_EQ(pair.link_thickness, link.thickness) << suit::name(t);
            EXPECT_EQ(pair.rest_standoff, layout.rest_standoff) << suit::name(t);
            EXPECT_EQ(pair.key_standoff, layout.key_standoff) << suit::name(t);
        }
        EXPECT_EQ(arms.large_arm.root, mirroredAcrossRight(k_any_arm_root)) << suit::name(t);
        EXPECT_EQ(arms.large_arm.segment_radius, k_utility_arm_segment_radius) << suit::name(t);
        EXPECT_EQ(arms.large_arm.link_thickness, 0 * mm) << suit::name(t);
        EXPECT_EQ(arms.large_arm.rest_standoff, 0) << suit::name(t);
        EXPECT_EQ(arms.large_arm.key_standoff, 0) << suit::name(t);
    }
}

// The link sections are the developer's (small "2 x 1 cm") and the concept's (the medium pair 30 %
// larger); the pins fit inside the links' clearance capsules.
TEST(DerivedCarrierArmsTest, LinkSectionsAreTheDocumentedFlatBars) {
    EXPECT_EQ(k_small_pair_link.width, 20 * mm);
    EXPECT_EQ(k_small_pair_link.thickness, 10 * mm);
    EXPECT_EQ(k_medium_pair_link.width, 26 * mm);
    EXPECT_EQ(k_medium_pair_link.thickness, 12 * mm);
    EXPECT_EQ(k_carrier_large_segment_count, 2);
    EXPECT_EQ(k_carrier_pair_max_segments, 5);
}

TEST(SuitCarriersTest, EachSuitsCarriersAreDerivedAndPresentExactlyPerItsCapacity) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        suit::WeaponCapacity const& capacity = suit::describe(t).capacity;
        SuitGeometryInputs const& in = k_suit_geometry_inputs[toUnderlying(t)];
        EXPECT_EQ(g.carriers,
                  derivedCarrierArms(g.body_proportions, capacity, in.small_pair, in.medium_pair,
                                     g.arm.root, g.arm.segment_lengths[0]))
            << suit::name(t);
        EXPECT_EQ(g.carriers.small_pair.segment_count > 0, capacity.small > 0) << suit::name(t);
        EXPECT_EQ(g.carriers.medium_pair.segment_count > 0, capacity.medium > 0) << suit::name(t);
        EXPECT_EQ(g.carriers.large_arm.segment_count > 0, capacity.large > 0) << suit::name(t);
        for (CarrierArmGeometry const* arm :
             {&g.carriers.small_pair, &g.carriers.medium_pair, &g.carriers.large_arm}) {
            if (arm->segment_count == 0) continue;
            EXPECT_GT(arm->segment_radius, 0 * mm) << suit::name(t);
            EXPECT_LT(arm->segment_radius, arm->segment_length) << suit::name(t);
        }
        if (g.carriers.medium_pair.segment_count > 0) {
            EXPECT_LE(g.carriers.small_pair.segment_length, g.carriers.medium_pair.segment_length)
                << suit::name(t);
            EXPECT_LT(g.carriers.small_pair.root.up, g.carriers.medium_pair.root.up)
                << suit::name(t);
        }
    }
}

TEST(SuitCarriersTest, LightHasOnlyTheSmallPairMediumAddsTheMediumPairHeavyHasAllThree) {
    CarrierArms const& light = suitGeometry(suit::SuitType::k_light).carriers;
    CarrierArms const& medium = suitGeometry(suit::SuitType::k_medium).carriers;
    CarrierArms const& heavy = suitGeometry(suit::SuitType::k_heavy).carriers;
    EXPECT_GT(light.small_pair.segment_count, 0);
    EXPECT_EQ(light.medium_pair.segment_count, 0);
    EXPECT_EQ(light.large_arm.segment_count, 0);
    EXPECT_GT(medium.small_pair.segment_count, 0);
    EXPECT_GT(medium.medium_pair.segment_count, 0);
    EXPECT_EQ(medium.large_arm.segment_count, 0);
    EXPECT_GT(heavy.small_pair.segment_count, 0);
    EXPECT_GT(heavy.medium_pair.segment_count, 0);
    EXPECT_GT(heavy.large_arm.segment_count, 0);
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

TEST(DerivedThrowOffsetTest, RecomputesFromTheDocumentedFormulaAndIsTheRowsThrowEntry) {
    FrameOffsetMm const root{.right = 10 * mm, .forward = -200 * mm, .up = 1500 * mm};
    FrameOffsetMm const release{.right = 229 * mm, .forward = 457 * mm, .up = 323 * mm};
    FrameOffsetMm const eye{.right = 0 * mm, .forward = 80 * mm, .up = 1700 * mm};
    EXPECT_EQ(derivedThrowOffset(root, release, eye),
              (FrameOffsetMm{.right = 239 * mm, .forward = 177 * mm, .up = 123 * mm}));
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        FrameOffsetMm const release_of_row = derivedArmReleaseOffset(g.arm.segment_lengths[0]);
        FrameOffsetMm const eye = eyeRestPoint(g.body_proportions);
        FrameOffsetMm const expected{
            .right = g.arm.root.right + release_of_row.right - eye.right,
            .forward = g.arm.root.forward + release_of_row.forward - eye.forward,
            .up = g.arm.root.up + release_of_row.up - eye.up};
        EXPECT_EQ(derivedThrowOffset(g.arm.root, release_of_row, eye), expected) << suit::name(t);
        EXPECT_EQ(firingOffset(t, FiringMount::k_throw), expected) << suit::name(t);
    }
}

TEST(MakeSuitGeometryTest, IgnoresTheThrowInputAndDerivesCarriersAndAnchors) {
    SuitGeometryInputs in = k_suit_geometry_inputs[toUnderlying(suit::SuitType::k_medium)];
    in.firing[toUnderlying(FiringMount::k_throw)] = {
        .right = 1 * mm, .forward = 2 * mm, .up = 3 * mm};
    SuitGeometry const g = makeSuitGeometry(in);
    EXPECT_EQ(
        g.firing[toUnderlying(FiringMount::k_throw)],
        derivedThrowOffset(g.arm.root, derivedArmReleaseOffset(k_utility_arm_weapon_segment_length),
                           eyeRestPoint(in.body_proportions)));
    EXPECT_EQ(g.carriers, derivedCarrierArms(in.body_proportions, suit::describe(in.type).capacity,
                                             in.small_pair, in.medium_pair, g.arm.root,
                                             k_utility_arm_weapon_segment_length));
    EXPECT_EQ(g.arm.hang, in.arm_hang);
    EXPECT_EQ(g.arm.fire_hint, in.arm_fire_hint);
    EXPECT_EQ(g.handover, derivedHandover(in.body_proportions, in.handover));
}

// --- The arm, release offset, hang angle, hand-over and pair lengths ---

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

TEST(UtilityArmGeometryTest, ReleaseOffsetIsTheRoundedTiltedAndLeanedFlingEnd) {
    double const tilt = 35.0 * std::numbers::pi / 180.0;
    double const lean = 10.0 * std::numbers::pi / 180.0;
    for (I32 const l_mm : {150, 200, 450}) {
        double const upper = 2.0 * l_mm;
        FrameOffsetMm const release = derivedArmReleaseOffset(l_mm * mm);
        EXPECT_EQ(release.right.numerical_value_in(mm), std::lround(upper * std::sin(tilt)));
        EXPECT_EQ(release.forward.numerical_value_in(mm),
                  k_utility_arm_hand_segment_length.numerical_value_in(mm) +
                      std::lround(upper * std::cos(tilt) * std::sin(lean)));
        EXPECT_EQ(release.up.numerical_value_in(mm),
                  std::lround(upper * std::cos(tilt) * std::cos(lean)));
    }
    EXPECT_EQ(derivedArmReleaseOffset(200 * mm),
              (FrameOffsetMm{.right = 229 * mm, .forward = 457 * mm, .up = 323 * mm}));
}

// Right and up strictly increase with l, forward - 400
// never decreases.
TEST(UtilityArmGeometryTest, ReleaseOffsetGrowsWithTheSegmentLength) {
    for (I32 l_mm = 150; l_mm < 450; l_mm += 10) {
        FrameOffsetMm const a = derivedArmReleaseOffset(l_mm * mm);
        FrameOffsetMm const b = derivedArmReleaseOffset((l_mm + 10) * mm);
        EXPECT_LT(a.right, b.right) << l_mm;
        EXPECT_LT(a.up, b.up) << l_mm;
        EXPECT_LE(a.forward - k_utility_arm_hand_segment_length,
                  b.forward - k_utility_arm_hand_segment_length)
            << l_mm;
        EXPECT_GE(a.forward, k_utility_arm_hand_segment_length) << l_mm;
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

TEST(DerivedHandoverTest, RecomputesFromTheDocumentedFormulaAndIsTheRowsHandover) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        BodyProportions const& p = g.body_proportions;
        HandoverKey const key = k_suit_geometry_inputs[toUnderlying(t)].handover;
        FrameOffsetMm const expected{.right = p.hip_half_width +
                                              std::max(p.hip_joint_radius, p.thigh_radius.start) +
                                              p.inflation + k_stow_gap,
                                     .forward = key.lead,
                                     .up = bodyLandmarks(p).hip_up + key.rise};
        EXPECT_EQ(derivedHandover(p, key), expected) << suit::name(t);
        EXPECT_EQ(g.handover, expected) << suit::name(t);
    }
}

// The key {50, 0} is the former fixed key: 50 mm ahead of the hip joints at their height.
TEST(DerivedHandoverTest, TheStartingKeyIsFiftyAheadAtHipHeight) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        FrameOffsetMm const anchor = derivedHandover(p, {.lead = 50 * mm, .rise = 0 * mm});
        EXPECT_EQ(anchor.forward, 50 * mm) << suit::name(t);
        EXPECT_EQ(anchor.up, bodyLandmarks(p).hip_up) << suit::name(t);
        FrameOffsetMm const moved = derivedHandover(p, {.lead = 120 * mm, .rise = -30 * mm});
        EXPECT_EQ(moved.right, anchor.right) << suit::name(t);
        EXPECT_EQ(moved.forward, 120 * mm) << suit::name(t);
        EXPECT_EQ(moved.up, anchor.up - 30 * mm) << suit::name(t);
    }
}

TEST(SuitCarriersTest, PairLayoutsKeepTheirRangesAndTheLargeArmIsTheWeaponArm) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        CarrierArms const& c = g.carriers;
        BodyLandmarks const land = bodyLandmarks(g.body_proportions);
        for (CarrierArmGeometry const* pair : {&c.small_pair, &c.medium_pair}) {
            if (pair->segment_count == 0) continue;
            EXPECT_GE(pair->segment_count, 3) << suit::name(t);
            EXPECT_LE(pair->segment_count, k_carrier_pair_max_segments) << suit::name(t);
            EXPECT_EQ(pair->segment_length.numerical_value_in(mm) % 10, 0) << suit::name(t);
            EXPECT_GE(pair->segment_length, 60 * mm) << suit::name(t);
            EXPECT_LE(pair->segment_length, 300 * mm) << suit::name(t);
            EXPECT_GT(pair->segment_length,
                      g.body_proportions.backpack_half_forward + 2 * pair->segment_radius)
                << suit::name(t);
            EXPECT_GE(pair->root.up, land.backpack_bottom) << suit::name(t);
            EXPECT_LE(pair->root.up, land.backpack_top) << suit::name(t);
            EXPECT_GE(pair->root.forward, land.backpack_rear) << suit::name(t);
            EXPECT_LE(pair->root.forward, land.backpack_forward) << suit::name(t);
            EXPECT_EQ(pair->root.up.numerical_value_in(mm) % 10, 0) << suit::name(t);
            EXPECT_EQ(pair->root.forward.numerical_value_in(mm) % 10, 0) << suit::name(t);
            EXPECT_LT(pair->rest_standoff, k_carrier_standoff_count) << suit::name(t);
            EXPECT_LT(pair->key_standoff, k_carrier_standoff_count) << suit::name(t);
            EXPECT_EQ(pair->root.right, backpackHalfRightAt(g.body_proportions, pair->root.up))
                << suit::name(t) << ": on the pack's side edge";
        }
        if (c.small_pair.segment_count > 0 && c.medium_pair.segment_count > 0) {
            EXPECT_LT(c.small_pair.root.up, c.medium_pair.root.up)
                << suit::name(t) << ": the small pair below the medium pair";
            EXPECT_LE(c.small_pair.segment_length, c.medium_pair.segment_length) << suit::name(t);
            EXPECT_LT(c.small_pair.segment_radius, c.medium_pair.segment_radius) << suit::name(t);
        }
        if (c.large_arm.segment_count > 0) {
            EXPECT_EQ(c.large_arm.segment_length, g.arm.segment_lengths[0]);
            EXPECT_EQ(c.large_arm.segment_radius, k_utility_arm_segment_radius);
        }
    }
}

// --- pairFoldWithinPack ---

// Below the pack's mid height a pair folds up and needs one link of room under the pack's top;
// at or above it, it folds down and needs one link of room over the pack's bottom. Each side's
// boundary is inclusive.
TEST(PairFoldWithinPackTest, FoldsUpBelowTheMidHeightAndDownFromItEachWithOneLinkOfRoom) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        SCOPED_TRACE(std::string(suit::name(t)));
        MilliMeterI32 low = land.backpack_bottom;
        while (2 * (low + 1 * mm) < land.backpack_bottom + land.backpack_top) low += 1 * mm;
        MilliMeterI32 const up_room = land.backpack_top - low;
        EXPECT_TRUE(pairFoldWithinPack(p, low, up_room));
        EXPECT_FALSE(pairFoldWithinPack(p, low, up_room + 1 * mm));
        MilliMeterI32 const high = low + 1 * mm;
        ASSERT_GE(2 * high, land.backpack_bottom + land.backpack_top);
        MilliMeterI32 const down_room = high - land.backpack_bottom;
        EXPECT_TRUE(pairFoldWithinPack(p, high, down_room));
        EXPECT_FALSE(pairFoldWithinPack(p, high, down_room + 1 * mm));
    }
}

// A root at the pack's top folds down and one at its bottom folds up, so a short link fits at
// either extreme.
TEST(PairFoldWithinPackTest, RootsAtThePacksTopAndBottomFoldInwardAndFitAShortLink) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        EXPECT_TRUE(pairFoldWithinPack(p, land.backpack_top, 1 * mm)) << suit::name(t);
        EXPECT_TRUE(pairFoldWithinPack(p, land.backpack_bottom, 1 * mm)) << suit::name(t);
    }
}

TEST(PairFoldWithinPackTest, EveryRowsPairsFoldWithinThePack) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        for (CarrierArmGeometry const* pair : {&g.carriers.small_pair, &g.carriers.medium_pair}) {
            if (pair->segment_count == 0) continue;
            EXPECT_TRUE(pairFoldWithinPack(g.body_proportions, pair->root.up, pair->segment_length))
                << suit::name(t);
        }
    }
}

// pairHolds includes the fold rule: over every admissible root height and link length on the
// row's pair, a pair whose fold leaves the pack never holds, and some pair that folds within it
// does.
TEST(PairFoldWithinPackTest, PairHoldsRejectsEveryPairWhoseFoldLeavesThePack) {
    int rejected = 0;
    int held = 0;
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        BodyProportions const& p = g.body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        for (int which = 0; which < 2; ++which) {
            CarrierArmGeometry const& row =
                which == 0 ? g.carriers.small_pair : g.carriers.medium_pair;
            if (row.segment_count == 0) continue;
            LinkSection const link = which == 0 ? k_small_pair_link : k_medium_pair_link;
            for (int up = 0; up <= 3000; up += 10) {
                MilliMeterI32 const root_up = up * mm;
                if (root_up < land.backpack_bottom || root_up > land.backpack_top) continue;
                for (int len = 60; len <= 300; len += 10) {
                    CarrierArmGeometry pair = row;
                    pair.root.up = root_up;
                    pair.root.right = backpackHalfRightAt(p, root_up);
                    pair.segment_length = len * mm;
                    bool const fits = pairFoldWithinPack(p, root_up, len * mm);
                    bool const holds = detail::pairHolds(p, pair, link);
                    if (!fits) {
                        EXPECT_FALSE(holds) << suit::name(t) << " up " << up << " len " << len;
                        ++rejected;
                    } else if (holds) {
                        ++held;
                    }
                }
            }
        }
    }
    EXPECT_GT(rejected, 0);
    EXPECT_GT(held, 0);
}

// --- derivedThrusters ---

TEST(DerivedThrustersTest, SuitThrustersIsTheRowsDerivedPrefix) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        std::array<ThrusterGeometry, k_max_thrusters> const derived = derivedThrusters(layoutOf(t));
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        ASSERT_EQ(thrusters.size(), g.thruster_entries) << suit::name(t);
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

// --- derivedSteepStandoff / derivedSteepStandoffs / firingSteepStandoff ---

constexpr MilliMeterI32 k_test_eye = 1600 * mm;
constexpr MilliMeterI32 k_test_held_half_up = 30 * mm;

// A body with only the fields `derivedSteepStandoff` reads set (no inflation, the helmet centred on
// the axis, so `L.chest_front` is `chest_front` and `L.head_front` is `head_front`); every other
// field zero.
constexpr BodyProportions steepBody(MilliMeterI32 chest_front, MilliMeterI32 head_front) {
    BodyProportions p{};
    p.shoulder_up = 1400 * mm;
    p.chest.half_forward = chest_front;
    p.helmet_half.forward = head_front;
    return p;
}

// The `clear` of `derivedSteepStandoff`'s contract.
constexpr MilliMeterI32 clearOf(MilliMeterI32 held_half_up) {
    return held_half_up + (2 * k_weapon_trigger_half_extents.up) + k_steep_aim_margin;
}

// A firing offset whose `lift` on `p` with eye `k_test_eye` is `lift`.
constexpr FrameOffsetMm offsetWithLift(BodyProportions const& p, MilliMeterI32 lift) {
    return FrameOffsetMm{
        .right = 150 * mm, .forward = 400 * mm, .up = lift - k_test_eye + p.shoulder_up};
}

// The documented formulas, recomputed.
SteepStandoff expectedStandoff(BodyProportions const& p, MilliMeterI32 eye, FrameOffsetMm o,
                               MilliMeterI32 held_half_up) {
    MilliMeterI32 const clear = clearOf(held_half_up);
    MilliMeterI32 const lift = o.up + eye - p.shoulder_up;
    BodyLandmarks const land = bodyLandmarks(p);
    return {.up = std::max(0 * mm, std::max(land.chest_front, land.head_front) + clear + lift),
            .down = std::max(0 * mm, land.chest_front + clear - lift)};
}

static_assert(derivedSteepStandoff(steepBody(120 * mm, 100 * mm), k_test_eye,
                                   offsetWithLift(steepBody(120 * mm, 100 * mm), 0 * mm),
                                   k_test_held_half_up)
                      .down > 0 * mm,
              "DerivedSteepStandoffIsUsableInAConstantExpression");

TEST(DerivedSteepStandoffTest, RecomputesTheDocumentedFormulasOverAGridOfInputs) {
    for (MilliMeterI32 const chest : {80 * mm, 120 * mm, 160 * mm}) {
        for (MilliMeterI32 const head : {60 * mm, 120 * mm, 200 * mm}) {
            BodyProportions const p = steepBody(chest, head);
            for (int lift_mm = -600; lift_mm <= 600; lift_mm += 50) {
                for (MilliMeterI32 const held : {0 * mm, 30 * mm, 75 * mm}) {
                    FrameOffsetMm const o = offsetWithLift(p, lift_mm * mm);
                    SteepStandoff const got = derivedSteepStandoff(p, k_test_eye, o, held);
                    EXPECT_EQ(got, expectedStandoff(p, k_test_eye, o, held))
                        << "chest " << chest.numerical_value_in(mm) << " head "
                        << head.numerical_value_in(mm) << " lift " << lift_mm << " held "
                        << held.numerical_value_in(mm);
                    EXPECT_GE(got.up, 0 * mm);
                    EXPECT_GE(got.down, 0 * mm);
                }
            }
        }
    }
}

TEST(DerivedSteepStandoffTest, DownIsPositiveBelowTheChestClearanceAndZeroAtAndAboveIt) {
    BodyProportions const p = steepBody(120 * mm, 100 * mm);
    MilliMeterI32 const edge = bodyLandmarks(p).chest_front + clearOf(k_test_held_half_up);
    auto const down = [&](MilliMeterI32 lift) {
        return derivedSteepStandoff(p, k_test_eye, offsetWithLift(p, lift), k_test_held_half_up)
            .down;
    };
    EXPECT_GT(down(edge - 1 * mm), 0 * mm);
    EXPECT_EQ(down(edge), 0 * mm);
    EXPECT_EQ(down(edge + 1 * mm), 0 * mm);
    EXPECT_EQ(down(edge + 200 * mm), 0 * mm);
}

TEST(DerivedSteepStandoffTest, UpClampsToZeroForALiftFarEnoughBelowTheShoulderLine) {
    BodyProportions const p = steepBody(120 * mm, 100 * mm);
    MilliMeterI32 const front = std::max(bodyLandmarks(p).chest_front, bodyLandmarks(p).head_front);
    MilliMeterI32 const edge = -(front + clearOf(k_test_held_half_up));
    auto const up = [&](MilliMeterI32 lift) {
        return derivedSteepStandoff(p, k_test_eye, offsetWithLift(p, lift), k_test_held_half_up).up;
    };
    EXPECT_GT(up(edge + 1 * mm), 0 * mm);
    EXPECT_EQ(up(edge), 0 * mm);
    EXPECT_EQ(up(edge - 300 * mm), 0 * mm);
}

TEST(DerivedSteepStandoffTest, UpClearsTheHeadWhenItIsDeeperThanTheChestAndDownDoesNot) {
    MilliMeterI32 const chest = 120 * mm;
    BodyProportions const shallow_head = steepBody(chest, chest - 40 * mm);
    BodyProportions const deep_head = steepBody(chest, chest + 50 * mm);
    FrameOffsetMm const o = offsetWithLift(shallow_head, 0 * mm);
    SteepStandoff const a = derivedSteepStandoff(shallow_head, k_test_eye, o, k_test_held_half_up);
    SteepStandoff const b = derivedSteepStandoff(deep_head, k_test_eye, o, k_test_held_half_up);
    EXPECT_EQ(a.up, chest + clearOf(k_test_held_half_up));
    EXPECT_EQ(b.up - a.up, 50 * mm);
    EXPECT_EQ(a.down, b.down);
}

TEST(DerivedSteepStandoffTest, ReadsOnlyTheDocumentedFields) {
    BodyProportions const p = steepBody(120 * mm, 100 * mm);
    FrameOffsetMm const o = offsetWithLift(p, 40 * mm);
    SteepStandoff const base = derivedSteepStandoff(p, k_test_eye, o, k_test_held_half_up);
    BodyProportions other = suitGeometry(suit::SuitType::k_heavy).body_proportions;
    other.shoulder_up = p.shoulder_up;
    other.inflation = p.inflation;
    other.chest.half_forward = p.chest.half_forward;
    other.helmet_forward = p.helmet_forward;
    other.helmet_half.forward = p.helmet_half.forward;
    FrameOffsetMm const moved{.right = -o.right, .forward = o.forward + 300 * mm, .up = o.up};
    EXPECT_EQ(derivedSteepStandoff(other, k_test_eye, moved, k_test_held_half_up), base);
}

TEST(DerivedSteepStandoffsTest, TheHandMountTakesTheMediumClassOnlyWithAMediumCarrier) {
    std::size_t const hand = toUnderlying(FiringMount::k_hand);
    std::size_t const sidearm = toUnderlying(FiringMount::k_sidearm);
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& row = suitGeometry(t);
        for (int const medium : {0, 1}) {
            suit::WeaponCapacity capacity = suit::describe(t).capacity;
            capacity.medium = static_cast<decltype(capacity.medium)>(medium);
            weapon::WeaponCategoryType const hand_class = medium > 0
                                                              ? weapon::WeaponCategoryType::k_medium
                                                              : weapon::WeaponCategoryType::k_small;
            auto const steep =
                derivedSteepStandoffs(row.body_proportions, row.eye_height, row.firing, capacity);
            EXPECT_EQ(steep[hand],
                      derivedSteepStandoff(row.body_proportions, row.eye_height, row.firing[hand],
                                           weaponClassTarget(hand_class).up))
                << suit::name(t) << " medium " << medium;
            EXPECT_EQ(
                steep[sidearm],
                derivedSteepStandoff(row.body_proportions, row.eye_height, row.firing[sidearm],
                                     weaponClassTarget(weapon::WeaponCategoryType::k_side_arm).up))
                << suit::name(t);
            for (FiringMount const m : {FiringMount::k_left_shoulder, FiringMount::k_right_shoulder,
                                        FiringMount::k_throw}) {
                EXPECT_EQ(steep[toUnderlying(m)], SteepStandoff{}) << suit::name(t);
            }
        }
    }
}

TEST(FiringSteepStandoffTest, FollowsTheDocumentedRuleForEverySuitAndMount) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& row = suitGeometry(t);
        weapon::WeaponCategoryType const hand_class = suit::describe(t).capacity.medium > 0
                                                          ? weapon::WeaponCategoryType::k_medium
                                                          : weapon::WeaponCategoryType::k_small;
        SteepStandoff const hand = firingSteepStandoff(t, FiringMount::k_hand);
        SteepStandoff const sidearm = firingSteepStandoff(t, FiringMount::k_sidearm);
        EXPECT_EQ(hand, derivedSteepStandoff(row.body_proportions, row.eye_height,
                                             firingOffset(t, FiringMount::k_hand),
                                             weaponClassTarget(hand_class).up))
            << suit::name(t);
        EXPECT_EQ(sidearm,
                  derivedSteepStandoff(
                      row.body_proportions, row.eye_height, firingOffset(t, FiringMount::k_sidearm),
                      weaponClassTarget(weapon::WeaponCategoryType::k_side_arm).up))
            << suit::name(t);
        EXPECT_GT(hand.up, 0 * mm) << suit::name(t);
        EXPECT_GT(hand.down, 0 * mm) << suit::name(t);
        EXPECT_GT(sidearm.up, 0 * mm) << suit::name(t);
        EXPECT_GT(sidearm.down, 0 * mm) << suit::name(t);
        for (FiringMount const m :
             {FiringMount::k_left_shoulder, FiringMount::k_right_shoulder, FiringMount::k_throw}) {
            EXPECT_EQ(firingSteepStandoff(t, m), SteepStandoff{}) << suit::name(t);
        }
        EXPECT_EQ(row.steep, derivedSteepStandoffs(row.body_proportions, row.eye_height, row.firing,
                                                   suit::describe(t).capacity))
            << suit::name(t);
    }
}

TEST(FiringSteepStandoffTest, TheRowPredicateRejectsASteepEntryThatBreaksAClause) {
    SuitGeometry const& good = suitGeometry(suit::SuitType::k_medium);
    EXPECT_TRUE(detail::steepHolds(good));
    SuitGeometry off_rule = good;
    off_rule.steep[toUnderlying(FiringMount::k_hand)].up += 1 * mm;
    EXPECT_FALSE(detail::steepHolds(off_rule));
    SuitGeometry shoulder = good;
    shoulder.steep[toUnderlying(FiringMount::k_left_shoulder)].down = 1 * mm;
    EXPECT_FALSE(detail::steepHolds(shoulder));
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

TEST(ThrusterBoneTest, FootOrbsRideTheirSidesShinAndEveryOtherRoleTheChest) {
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
        Bone const shin = side == ThrusterSide::k_left ? Bone::k_left_shin : Bone::k_right_shin;
        EXPECT_EQ(thrusterBone(pod(ThrusterRole::k_foot_rear)), shin);
        EXPECT_EQ(thrusterBone(pod(ThrusterRole::k_foot_outer)), shin);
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
              {R::k_main_lower, R::k_main_upper, R::k_shoulder, R::k_foot_rear}},
          Row{suit::SuitType::k_heavy,
              {R::k_main_lower, R::k_main_upper, R::k_main_lower_outer, R::k_main_rear,
               R::k_shoulder, R::k_waist, R::k_foot_rear, R::k_foot_outer}}}) {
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
                                        ThrusterRole::k_foot_rear, ThrusterRole::k_foot_outer}) {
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
    return r == ThrusterRole::k_foot_rear || r == ThrusterRole::k_foot_outer;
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

// The grid the doc promises: right and forward on 5 mm (feet: right offset from the hip on 5 mm);
// up on 5 mm from the belt (mains, waist), the ankle (feet) or absolutely (shoulder).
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
            EXPECT_TRUE(onFive(mmOf(c.forward))) << what;
            if (placement::isFoot(twin.role)) {
                EXPECT_TRUE(onFive(mmOf(c.right - p.hip_half_width))) << what;
                EXPECT_TRUE(onFive(mmOf(c.up - p.ankle_up))) << what;
            } else if (twin.role == ThrusterRole::k_shoulder) {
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

// The heavy's outer foot orb: back from the ankle line by the smallest 5 mm step that puts it at
// least K from the waist orb's straight-down column (at the waist's own depth), and no further.
TEST(DerivedThrusterLayoutTest, TheOuterFootOrbIsSetBackJustFarEnoughToClearTheWaistColumn) {
    using placement::mmOf;
    ThrusterLayout const layout = layoutOf(suit::SuitType::k_heavy);
    std::optional<ThrusterPlacement> const outer =
        placement::twinOf(layout, ThrusterRole::k_foot_outer);
    std::optional<ThrusterPlacement> const waist = placement::twinOf(layout, ThrusterRole::k_waist);
    std::optional<ThrusterPlacement> const rear =
        placement::twinOf(layout, ThrusterRole::k_foot_rear);
    ASSERT_TRUE(outer.has_value());
    ASSERT_TRUE(waist.has_value());
    ASSERT_TRUE(rear.has_value());
    long long const k = placement::kClearance();
    long long const dx = mmOf(waist->center.right - outer->center.right);
    long long const f = mmOf(outer->center.forward);
    long long const w = mmOf(waist->center.forward);
    EXPECT_LE(f, 0);
    EXPECT_TRUE(placement::onFive(f));
    EXPECT_GE((dx * dx) + ((f - w) * (f - w)), k * k);
    for (long long g = f + 5; g <= 0; g += 5) {
        EXPECT_LT((dx * dx) + ((g - w) * (g - w)), k * k) << g;
    }
    EXPECT_EQ(outer->center.up, rear->center.up);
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

TEST(DerivedHandoverTest, TakesTheLargerOfTheHipBallAndTheThighStart) {
    for (int const ball_over_thigh : {12, -12}) {
        BodyProportions p = suitGeometry(suit::SuitType::k_medium).body_proportions;
        p.hip_joint_radius = p.thigh_radius.start + ball_over_thigh * mm;
        MilliMeterI32 const widest = std::max(p.hip_joint_radius, p.thigh_radius.start);
        MilliMeterI32 const right = p.hip_half_width + widest + p.inflation + k_stow_gap;
        EXPECT_EQ(derivedHandover(p, {.lead = 50 * mm, .rise = 0 * mm}),
                  (FrameOffsetMm{.right = right, .forward = 50 * mm, .up = p.hip_up}))
            << ball_over_thigh;
    }
}

TEST(DerivedHandoverTest, TheAnchorLiesOutsideTheDrawnRightThighAndHipBall) {
    std::size_t const right_side = k_body_center_part_count + k_body_side_part_count;
    std::size_t const ball = right_side + (toUnderlying(BodyPartKind::k_hip_joint) -
                                           toUnderlying(BodyPartKind::k_shoulder_joint));
    std::size_t const thigh = right_side + (toUnderlying(BodyPartKind::k_thigh) -
                                            toUnderlying(BodyPartKind::k_shoulder_joint));
    for (suit::SuitType const t : k_suits) {
        std::span<BodyPart const> const body = suitBody(t);
        ASSERT_EQ(body[ball].kind, BodyPartKind::k_hip_joint);
        ASSERT_EQ(body[thigh].kind, BodyPartKind::k_thigh);
        FrameOffsetMm const& anchor = suitGeometry(t).handover;
        for (std::size_t const i : {ball, thigh}) {
            EXPECT_GT(bodyPartOutsideMm(body[i], mmOf(anchor.right), mmOf(anchor.forward),
                                        mmOf(anchor.up)),
                      0.0)
                << suit::name(t) << " part " << i;
        }
    }
}

// --- The simple pass: arm hang, thruster drop, stow seat ---

TEST(UtilityArmGeometryTest, EveryRowsHangIsStraightBackThenStraightDown) {
    for (suit::SuitType const t : k_suits) {
        ArmHang const& hang = suitGeometry(t).arm.hang;
        EXPECT_EQ(hang.segment1_back, 90 * deg) << suit::name(t);
        EXPECT_EQ(hang.segment2_back, 180 * deg) << suit::name(t);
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

}  // namespace
}  // namespace unbound
