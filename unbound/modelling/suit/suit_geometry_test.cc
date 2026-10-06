#include "unbound/modelling/suit/suit_geometry.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

ThrusterLayout layoutOf(suit::SuitType t) {
    return k_suit_geometry_inputs[toUnderlying(t)].thrusters;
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

// -- Attachments derived from the body (PLAN-suit-body-model) ----------------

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

// R2: the inner mains' tops are the pack's bottom face, they sit behind the drawn lower back, and
// the pack's bottom face spans them.
TEST(SuitAttachmentTest, TheInnerMainsHoldThePacksBottomEdgeBehindTheLowerBack) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        std::size_t const i = rightTwinOf(t, ThrusterRole::k_main_lower);
        ASSERT_LT(i, k_max_thrusters) << suit::name(t);
        ThrusterGeometry const& main = suitThrusters(t)[i];
        EXPECT_EQ(main.center.up + main.radius, backpack.a.up - backpack.half_extents.up)
            << suit::name(t);
        EXPECT_LE(main.center.forward + main.radius, bodyLandmarks(p).waist_back) << suit::name(t);
        EXPECT_EQ(backpack.taper_bottom_half_right, main.center.right + main.radius)
            << suit::name(t);
    }
}

// R4: the shoulder orbs at chin height, their outer edge at the shoulder joint's (grown by the
// full inflation), behind the chest.
TEST(SuitAttachmentTest, ShoulderOrbsSitAtChinHeightOverAndBehindTheShoulders) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        std::size_t const i = rightTwinOf(t, ThrusterRole::k_shoulder);
        ASSERT_LT(i, k_max_thrusters) << suit::name(t);
        ThrusterGeometry const& pod = suitThrusters(t)[i];
        MilliMeterI32 const edge = p.shoulder_half_width + p.shoulder_joint_radius + p.inflation;
        EXPECT_LE(absMm(pod.center.right + pod.radius - edge), pod.radius) << suit::name(t);
        EXPECT_LE(absMm(pod.center.up - p.chin_up), 2 * pod.radius) << suit::name(t);
        EXPECT_LT(pod.center.forward + pod.radius, -(p.chest.half_forward + p.inflation))
            << suit::name(t);
    }
}

// R6: the ankle orbs behind the ankle within a radius of its height, the outer one outside the
// hip joints' width, the heavy's inner one inside it at the same depth and height.
TEST(SuitAttachmentTest, AnkleOrbsSitBehindTheAnklesOutsideAndInside) {
    for (suit::SuitType const t : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        std::size_t const outer_index = rightTwinOf(t, ThrusterRole::k_ankle_outer);
        ASSERT_LT(outer_index, k_max_thrusters) << suit::name(t);
        ThrusterGeometry const& outer = suitThrusters(t)[outer_index];
        EXPECT_GT(outer.center.right, p.hip_half_width) << suit::name(t);
        EXPECT_LT(outer.center.forward, 0 * mm) << suit::name(t);
        EXPECT_LE(absMm(outer.center.up - p.ankle_up), outer.radius) << suit::name(t);
        std::size_t const inner_index = rightTwinOf(t, ThrusterRole::k_ankle_inner);
        if (inner_index == k_max_thrusters) continue;
        ThrusterGeometry const& inner = suitThrusters(t)[inner_index];
        EXPECT_GT(inner.center.right, 0 * mm) << suit::name(t);
        EXPECT_LT(inner.center.right, p.hip_half_width) << suit::name(t);
        EXPECT_EQ(inner.center.forward, outer.center.forward) << suit::name(t);
        EXPECT_EQ(inner.center.up, outer.center.up) << suit::name(t);
    }
}

TEST(SuitAttachmentTest, ArmRootIsOnTheBackpacksTopRearEdgeRightOfCentreOnlyWithALargeCarrier) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        FrameOffsetMm const root = suitGeometry(t).arm.root;
        MilliMeterI32 const expected_right = suit::describe(t).capacity.large > 0
                                                 ? -suitGeometry(t).carriers.large_arm.root.right
                                                 : backpack.a.right;
        EXPECT_EQ(root.right, expected_right) << suit::name(t);
        EXPECT_EQ(root.forward, backpack.a.forward - backpack.half_extents.forward)
            << suit::name(t);
        EXPECT_EQ(root.up, bodyLandmarks(suitGeometry(t).body_proportions).backpack_top)
            << suit::name(t);
        EXPECT_LE(absMm(root.up - (backpack.a.up + backpack.half_extents.up)), 1 * mm)
            << suit::name(t);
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
        {.role = ThrusterRole::k_ankle_outer,
         .center = {.right = 180 * mm, .forward = -120 * mm, .up = 100 * mm}},
    }},
    .pair_count = 3};

TEST(MakeSuitGeometryTest, TheThrustersAreTheLayoutsDerivedOrbs) {
    SuitGeometry const& light = suitGeometry(suit::SuitType::k_light);
    SuitGeometryInputs const in{.type = light.type,
                                .body_proportions = light.body_proportions,
                                .thrusters = k_hand_made_layout,
                                .firing = light.firing,
                                .weapon_arm_segment_length = 200 * mm};
    SuitGeometry const made = makeSuitGeometry(in);
    EXPECT_EQ(made.thruster_entries, thrusterEntries(in.thrusters));
    EXPECT_EQ(made.thrusters, derivedThrusters(in.thrusters));
    EXPECT_EQ(made.body, buildBody(in.body_proportions));
    EXPECT_EQ(made.core_body, buildCoreBody(in.body_proportions));
    EXPECT_EQ(made.eye_height, in.body_proportions.eye_up);
    EXPECT_EQ(made.arm.root, derivedArmRoot(in.body_proportions, 0 * mm));
}

// -- Carrier arms and rests (PLAN-weapon-carrier-arms) ------------------------

using Category = weapon::WeaponCategoryType;

constexpr std::array<MilliMeterI32, 3> k_any_lengths = {{230 * mm, 290 * mm, 300 * mm}};
constexpr FrameOffsetMm k_any_arm_root{.right = 150 * mm, .forward = -210 * mm, .up = 1700 * mm};
constexpr MilliMeterI32 k_any_l = 260 * mm;
constexpr MilliMeterI32 k_any_floor = 1300 * mm;

TEST(DerivedCarrierArmsTest, PresenceFollowsEachCapacityClassIndependently) {
    BodyProportions const& p = suitGeometry(suit::SuitType::k_heavy).body_proportions;
    for (U8 small = 0; small <= 1; ++small) {
        for (U8 medium = 0; medium <= 1; ++medium) {
            for (U8 large = 0; large <= 1; ++large) {
                suit::WeaponCapacity const capacity{
                    .sidearm = 1, .small = small, .medium = medium, .large = large};
                CarrierArms const arms = derivedCarrierArms(p, capacity, k_any_lengths,
                                                            k_any_arm_root, k_any_l, k_any_floor);
                std::array<std::pair<CarrierArmGeometry const*, U8>, 3> const cases = {{
                    {&arms.small_pair, small},
                    {&arms.medium_pair, medium},
                    {&arms.large_arm, large},
                }};
                for (std::size_t i = 0; i < cases.size(); ++i) {
                    CarrierArmGeometry const& arm = *cases[i].first;
                    if (cases[i].second == 0) {
                        EXPECT_EQ(arm.segment_count, 0) << i;
                        EXPECT_EQ(arm.segment_length, 0 * mm) << i;
                        EXPECT_EQ(arm.segment_radius, 0 * mm) << i;
                    } else {
                        EXPECT_EQ(arm.segment_count, i < 2 ? k_carrier_pair_segment_count
                                                           : k_carrier_large_segment_count)
                            << i;
                        EXPECT_EQ(arm.segment_length, i < 2 ? k_any_lengths[i] : k_any_l) << i;
                        EXPECT_GT(arm.segment_radius, 0 * mm) << i;
                    }
                }
                // An absent carrier keeps its root.
                CarrierArms const full =
                    derivedCarrierArms(p, {.sidearm = 1, .small = 1, .medium = 1, .large = 1},
                                       k_any_lengths, k_any_arm_root, k_any_l, k_any_floor);
                EXPECT_EQ(arms.small_pair.root, full.small_pair.root);
                EXPECT_EQ(arms.medium_pair.root, full.medium_pair.root);
                EXPECT_EQ(arms.large_arm.root, full.large_arm.root);
            }
        }
    }
}

TEST(DerivedCarrierArmsTest, PairsHaveFiveSegmentsAndTheLargeArmTwo) {
    EXPECT_EQ(k_carrier_pair_segment_count, 5);
    EXPECT_EQ(k_carrier_large_segment_count, 2);
}

TEST(DerivedCarrierArmsTest, RootsFollowTheDocumentedFormulaAndOrder) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        CarrierArms const arms = derivedCarrierArms(
            p, {.sidearm = 1, .small = 1, .medium = 1, .large = 1}, k_any_lengths, k_any_arm_root,
            k_any_l, suitGeometry(t).stow_floor_up);
        MilliMeterI32 const small_up = suitGeometry(t).stow_floor_up;
        MilliMeterI32 const medium_up = land.backpack_top;
        FrameOffsetMm const small{.right = backpackHalfRightAt(p, small_up),
                                  .forward = land.backpack_forward,
                                  .up = small_up};
        FrameOffsetMm const medium{.right = backpackHalfRightAt(p, medium_up),
                                   .forward = land.backpack_forward,
                                   .up = medium_up};
        FrameOffsetMm const large = mirroredAcrossRight(k_any_arm_root);
        EXPECT_EQ(arms.small_pair.root, small) << suit::name(t);
        EXPECT_EQ(arms.medium_pair.root, medium) << suit::name(t);
        EXPECT_EQ(arms.large_arm.root, large) << suit::name(t);
        EXPECT_LT(arms.small_pair.root.up, arms.medium_pair.root.up) << suit::name(t);
        EXPECT_GT(arms.small_pair.root.right, 0 * mm) << suit::name(t);
        EXPECT_GT(arms.medium_pair.root.right, 0 * mm) << suit::name(t);
        EXPECT_LT(arms.large_arm.root.right, 0 * mm) << suit::name(t);
    }
}

TEST(DerivedCarrierArmsTest, RadiiAreTheDocumentedFractionsOfTheUpperArmRadius) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        CarrierArms const arms = derivedCarrierArms(
            p, {.sidearm = 1, .small = 1, .medium = 1, .large = 1}, k_any_lengths, k_any_arm_root,
            k_any_l, suitGeometry(t).stow_floor_up);
        EXPECT_EQ(arms.small_pair.segment_radius, p.upper_arm_radius.start / 4) << suit::name(t);
        EXPECT_EQ(arms.medium_pair.segment_radius, p.upper_arm_radius.start * 3 / 10)
            << suit::name(t);
        EXPECT_EQ(arms.large_arm.segment_radius, k_utility_arm_segment_radius) << suit::name(t);
        EXPECT_LT(arms.small_pair.segment_radius, arms.medium_pair.segment_radius);
    }
}

TEST(SuitCarriersTest, EachSuitsCarriersAreDerivedAndPresentExactlyPerItsCapacity) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        suit::WeaponCapacity const& capacity = suit::describe(t).capacity;
        EXPECT_EQ(g.carriers, derivedCarrierArms(
                                  g.body_proportions, capacity,
                                  k_suit_geometry_inputs[toUnderlying(t)].carrier_segment_lengths,
                                  g.arm.root, g.arm.segment_lengths[0], g.stow_floor_up))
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
            EXPECT_LT(g.carriers.small_pair.segment_length, g.carriers.medium_pair.segment_length)
                << suit::name(t);
        }
        EXPECT_LE(g.carriers.medium_pair.root.up, g.arm.root.up) << suit::name(t);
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

TEST(DerivedArmRootTest, RecomputesFromTheDocumentedFormulaOnAndRightOfCentre) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        for (MilliMeterI32 const right : {0 * mm, 120 * mm}) {
            FrameOffsetMm const root = derivedArmRoot(p, right);
            EXPECT_EQ(root.right, right) << suit::name(t);
            EXPECT_EQ(root.forward, land.backpack_rear) << suit::name(t);
            EXPECT_EQ(root.up, land.backpack_top) << suit::name(t);
        }
    }
}

// PLAN-utility-arm-layout Design §2: the root on the pack's top rear edge, on the centre plane
// without a large carrier, right of it and on the pack's top with one; the large arm its twin.
TEST(SuitGeometryTest, UtilityArmRootAndRadiusAreDerivedPerSuit) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        EXPECT_EQ(g.arm.root, derivedArmRoot(g.body_proportions, g.arm.root.right))
            << suit::name(t);
        EXPECT_EQ(g.arm.segment_radius, k_utility_arm_segment_radius) << suit::name(t);
        if (suit::describe(t).capacity.large == 0) {
            EXPECT_EQ(g.arm.root.right, 0 * mm) << suit::name(t);
        } else {
            EXPECT_GT(g.arm.root.right, 0 * mm) << suit::name(t);
            EXPECT_LE(g.arm.root.right + k_utility_arm_segment_radius,
                      g.body_proportions.backpack_top_half_right)
                << suit::name(t);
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
    EXPECT_EQ(g.firing[toUnderlying(FiringMount::k_throw)],
              derivedThrowOffset(g.arm.root, derivedArmReleaseOffset(in.weapon_arm_segment_length),
                                 eyeRestPoint(in.body_proportions)));
    EXPECT_EQ(g.carriers, derivedCarrierArms(in.body_proportions, suit::describe(in.type).capacity,
                                             in.carrier_segment_lengths, g.arm.root,
                                             in.weapon_arm_segment_length,
                                             derivedStowFloor(in.body_proportions, in.thrusters)));
    EXPECT_EQ(g.arm.hang, in.arm_hang);
    EXPECT_EQ(g.arm.fire_hint, in.arm_fire_hint);
    EXPECT_EQ(g.handover, derivedHandover(in.body_proportions));
    EXPECT_EQ(g.swing, derivedSwing(in.body_proportions));
}

// --- PLAN-utility-arm-rig: the arm, release offset, hang angle, hand-over and pair lengths ---

// PLAN-utility-arm-layout L3: two equal weapon-arm segments and the 400 mm hand segment.
TEST(UtilityArmGeometryTest, EverySuitHasTwoEqualSegmentsTheHandSegmentAndTheSharedRadius) {
    EXPECT_EQ(k_utility_arm_hand_segment_length, 400 * mm);
    EXPECT_EQ(k_utility_arm_segment_radius, 35 * mm);
    for (suit::SuitType const t : k_suits) {
        std::array<MilliMeterI32, 3> const& lengths = suitGeometry(t).arm.segment_lengths;
        EXPECT_EQ(lengths[1], lengths[0]) << suit::name(t);
        EXPECT_EQ(lengths[2], k_utility_arm_hand_segment_length) << suit::name(t);
        EXPECT_EQ(lengths[0].numerical_value_in(mm) % 10, 0) << suit::name(t);
        EXPECT_GE(lengths[0], 150 * mm) << suit::name(t);
        EXPECT_LE(lengths[0], 450 * mm) << suit::name(t);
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

// PLAN-utility-arm-layout test contract: right and up strictly increase with l, forward - 400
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

TEST(UtilityArmGeometryTest, IdleTiltBackIsAMultipleOfFiveDegreesWithinAnEighthTurn) {
    for (suit::SuitType const t : k_suits) {
        auto const theta = suitGeometry(t).arm.idle_tilt_back.numerical_value_in(deg);
        EXPECT_GE(theta, 0) << suit::name(t);
        EXPECT_LE(theta, 45) << suit::name(t);
        EXPECT_EQ(theta % 5, 0) << suit::name(t);
    }
}

TEST(DerivedHandoverTest, RecomputesFromTheDocumentedFormulaAndIsTheRowsHandover) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        BodyProportions const& p = g.body_proportions;
        FrameOffsetMm const expected{
            .right = p.hip_half_width + p.hip_joint_radius + p.inflation + k_stow_gap,
            .forward = k_handover_lead,
            .up = bodyLandmarks(p).hip_up};
        EXPECT_EQ(derivedHandover(p), expected) << suit::name(t);
        EXPECT_EQ(g.handover, expected) << suit::name(t);
        EXPECT_EQ(derivedHandover(p).right, derivedSwing(p).right) << suit::name(t);
    }
}

// PLAN-weapon-stow-and-equip: the swing anchor beside the right hip.
TEST(DerivedSwingTest, RecomputesFromTheDocumentedFormulaAndIsTheRowsSwing) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        BodyProportions const& p = g.body_proportions;
        FrameOffsetMm const expected{
            .right = p.hip_half_width + p.hip_joint_radius + p.inflation + k_stow_gap,
            .forward = 0 * mm,
            .up = bodyLandmarks(p).hip_up};
        EXPECT_EQ(derivedSwing(p), expected) << suit::name(t);
        EXPECT_EQ(g.swing, expected) << suit::name(t);
    }
}

TEST(SuitCarriersTest, PairLengthsFollowTheNumbersRuleAndTheLargeArmIsTheWeaponArm) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        CarrierArms const& c = g.carriers;
        for (CarrierArmGeometry const* pair : {&c.small_pair, &c.medium_pair}) {
            if (pair->segment_count == 0) continue;
            EXPECT_EQ(pair->segment_count, k_carrier_pair_segment_count) << suit::name(t);
            EXPECT_EQ(pair->segment_length.numerical_value_in(mm) % 10, 0) << suit::name(t);
            EXPECT_GT(pair->segment_length,
                      g.body_proportions.backpack_half_forward + 2 * pair->segment_radius)
                << suit::name(t);
        }
        if (c.small_pair.segment_count > 0 && c.medium_pair.segment_count > 0) {
            EXPECT_LE(c.small_pair.segment_length, c.medium_pair.segment_length) << suit::name(t);
            EXPECT_LT(c.small_pair.segment_radius, c.medium_pair.segment_radius) << suit::name(t);
        }
        if (c.large_arm.segment_count > 0) {
            EXPECT_EQ(c.large_arm.segment_length, g.arm.segment_lengths[0]);
            EXPECT_EQ(c.large_arm.segment_radius, k_utility_arm_segment_radius);
        }
    }
}

// --- PLAN-thruster-orbs: derivedThrusters ---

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

// --- Proportions (PLAN-mannequin-skeleton A2), the paragraph on k_suit_geometries ---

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

// --- PLAN-thruster-orbs: thrusterEntries, derivedThrusters' formula, thrusterBone ---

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

TEST(ThrusterBoneTest, AnkleOrbsRideTheirSidesShinAndEveryOtherRoleTheChest) {
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        MilliMeterI32 const right = side == ThrusterSide::k_left ? -50 * mm : 50 * mm;
        auto const pod = [&](ThrusterRole role) {
            return ThrusterGeometry{.center = {.right = right, .forward = 0 * mm, .up = 300 * mm},
                                    .radius = 30 * mm,
                                    .side = side,
                                    .role = role};
        };
        for (ThrusterRole const role :
             {ThrusterRole::k_main_lower, ThrusterRole::k_main_upper,
              ThrusterRole::k_main_lower_outer, ThrusterRole::k_main_upper_outer,
              ThrusterRole::k_shoulder, ThrusterRole::k_hip}) {
            EXPECT_EQ(thrusterBone(pod(role)), Bone::k_chest) << static_cast<int>(role);
        }
        Bone const shin = side == ThrusterSide::k_left ? Bone::k_left_shin : Bone::k_right_shin;
        EXPECT_EQ(thrusterBone(pod(ThrusterRole::k_ankle_outer)), shin);
        EXPECT_EQ(thrusterBone(pod(ThrusterRole::k_ankle_inner)), shin);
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
              {R::k_main_lower, R::k_main_upper, R::k_shoulder, R::k_ankle_outer}},
          Row{suit::SuitType::k_heavy,
              {R::k_main_lower, R::k_main_upper, R::k_main_lower_outer, R::k_main_upper_outer,
               R::k_shoulder, R::k_hip, R::k_ankle_outer, R::k_ankle_inner}}}) {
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

// --- thrusterPlacementRelationsHold ---

BodyProportions bodyOf(suit::SuitType t) {
    return k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
}

FrameOffsetMm& twinOf(ThrusterLayout& layout, ThrusterRole role) {
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        if (layout.right[q].role == role) return layout.right[q].center;
    }
    ADD_FAILURE() << "no twin of the role";
    return layout.right[0].center;
}

// The guards below re-check, from the documented clauses, the relations a variant must leave
// intact, so each variant is known to break only the relation its test names.

// R1's ball clause: the balls of `derivedThrusters(layout)` are pairwise disjoint.
bool ballsDisjoint(ThrusterLayout const& layout) {
    std::array<ThrusterGeometry, k_max_thrusters> const t = derivedThrusters(layout);
    std::size_t const n = thrusterEntries(layout);
    double const two_r = 2.0 * static_cast<double>(layout.pod_radius.numerical_value_in(mm));
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            double const dx = (t[i].center.right - t[j].center.right).numerical_value_in(mm);
            double const dy = (t[i].center.forward - t[j].center.forward).numerical_value_in(mm);
            double const dz = (t[i].center.up - t[j].center.up).numerical_value_in(mm);
            if (std::sqrt((dx * dx) + (dy * dy) + (dz * dz)) < two_r) return false;
        }
    }
    return true;
}

// R2: the inner mains under the pack's lower edge and spanning it.
bool innerMainsSeatThePack(BodyProportions const& body, ThrusterLayout layout) {
    BodyLandmarks const land = bodyLandmarks(body);
    FrameOffsetMm const lower = twinOf(layout, ThrusterRole::k_main_lower);
    MilliMeterI32 const r = layout.pod_radius;
    return lower.up + r == land.backpack_bottom && lower.forward + r <= land.waist_back &&
           body.backpack_bottom_half_right == lower.right + r;
}

// R7: the pack's taper and rounding.
bool packTapers(BodyProportions const& body) {
    BodyLandmarks const land = bodyLandmarks(body);
    return 0 * mm < body.backpack_bottom_half_right &&
           body.backpack_bottom_half_right < body.backpack_top_half_right &&
           0 * mm <= body.backpack_rounding &&
           body.backpack_rounding < body.backpack_half_forward &&
           land.backpack_bottom < land.backpack_top;
}

void expectOthersIntact(BodyProportions const& body, ThrusterLayout const& layout,
                        bool check_r2 = true, bool check_r7 = true) {
    EXPECT_TRUE(ballsDisjoint(layout));
    if (check_r2) EXPECT_TRUE(innerMainsSeatThePack(body, layout));
    if (check_r7) EXPECT_TRUE(packTapers(body));
}

TEST(ThrusterPlacementRelationsTest, HoldForEverySuitRow) {
    for (suit::SuitType const t : k_suits) {
        EXPECT_TRUE(thrusterPlacementRelationsHold(t, bodyOf(t), layoutOf(t))) << suit::name(t);
        expectOthersIntact(bodyOf(t), layoutOf(t));
    }
}

TEST(ThrusterPlacementRelationsTest, FailWhenTheInnerMainIsLiftedOffThePackEdge) {
    BodyProportions const body = bodyOf(suit::SuitType::k_medium);
    ThrusterLayout layout = layoutOf(suit::SuitType::k_medium);
    twinOf(layout, ThrusterRole::k_main_lower).up += 1 * mm;
    expectOthersIntact(body, layout, /*check_r2=*/false);
    EXPECT_FALSE(innerMainsSeatThePack(body, layout));
    EXPECT_FALSE(thrusterPlacementRelationsHold(suit::SuitType::k_medium, body, layout));
}

TEST(ThrusterPlacementRelationsTest, FailWhenTheUpperMainIsAsFlatAsItIsSteep) {
    BodyProportions const body = bodyOf(suit::SuitType::k_medium);
    ThrusterLayout layout = layoutOf(suit::SuitType::k_medium);
    FrameOffsetMm const lower = twinOf(layout, ThrusterRole::k_main_lower);
    FrameOffsetMm& upper = twinOf(layout, ThrusterRole::k_main_upper);
    upper.up = lower.up + (upper.right - lower.right);
    expectOthersIntact(body, layout);
    EXPECT_FALSE(thrusterPlacementRelationsHold(suit::SuitType::k_medium, body, layout));
}

TEST(ThrusterPlacementRelationsTest, FailWhenTheShouldersOuterEdgeMovesByMoreThanTheRadius) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const body = bodyOf(t);
        ThrusterLayout const layout = layoutOf(t);
        MilliMeterI32 const r = layout.pod_radius;
        // The shoulder joint's outer edge, which R4 holds the orb's outer edge to within `r`.
        MilliMeterI32 const edge =
            body.shoulder_half_width + body.shoulder_joint_radius + body.inflation;
        ThrusterLayout outward = layout;
        twinOf(outward, ThrusterRole::k_shoulder).right = edge + 1 * mm;  // outer edge r + 1 out
        expectOthersIntact(body, outward);
        EXPECT_FALSE(thrusterPlacementRelationsHold(t, body, outward)) << suit::name(t);
        ThrusterLayout inward = layout;
        twinOf(inward, ThrusterRole::k_shoulder).right = edge - (2 * r) - 1 * mm;  // r + 1 in
        if (ballsDisjoint(inward)) {
            EXPECT_FALSE(thrusterPlacementRelationsHold(t, body, inward)) << suit::name(t);
        }
    }
}

TEST(ThrusterPlacementRelationsTest, FailWhenTheHipIsAboveTheChestJoint) {
    ThrusterLayout layout = layoutOf(suit::SuitType::k_heavy);
    BodyProportions const body = bodyOf(suit::SuitType::k_heavy);
    twinOf(layout, ThrusterRole::k_hip).up = body.chest_joint_up + 1 * mm;
    expectOthersIntact(body, layout);
    EXPECT_FALSE(thrusterPlacementRelationsHold(suit::SuitType::k_heavy, body, layout));
}

TEST(ThrusterPlacementRelationsTest, FailWhenTheAnkleOrbsDoNotShareTheirHeight) {
    BodyProportions const body = bodyOf(suit::SuitType::k_heavy);
    ThrusterLayout layout = layoutOf(suit::SuitType::k_heavy);
    twinOf(layout, ThrusterRole::k_ankle_inner).up += 1 * mm;
    expectOthersIntact(body, layout);
    EXPECT_FALSE(thrusterPlacementRelationsHold(suit::SuitType::k_heavy, body, layout));
}

TEST(ThrusterPlacementRelationsTest, FailWhenThePacksBottomIsWiderThanItsTop) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions body = bodyOf(t);
        ThrusterLayout const layout = layoutOf(t);
        // Narrow the top below the bottom; the bottom stays on the inner mains (R2).
        body.backpack_top_half_right = body.backpack_bottom_half_right - 1 * mm;
        expectOthersIntact(body, layout, /*check_r2=*/true, /*check_r7=*/false);
        EXPECT_FALSE(packTapers(body));
        EXPECT_FALSE(thrusterPlacementRelationsHold(t, body, layout)) << suit::name(t);
    }
}

// PLAN-body-proportions: the silhouette targets and the rows' graded proportions, as relations.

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
        EXPECT_LT(p.abdomen.rounding, p.shoulder_up - p.chest_joint_up) << suit::name(t);
        EXPECT_LT(p.pelvis.rounding, p.chest_joint_up - p.abdomen_joint_up) << suit::name(t);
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

// --- PLAN-compact-pods C6: the stow floor ---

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
              ThrusterRole::k_main_lower_outer, ThrusterRole::k_main_upper_outer}) {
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

TEST(DerivedStowFloorTest, ShoulderHipAndAnkleTwinsNeverRaiseIt) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        MilliMeterI32 const high = land.backpack_top - (20 * mm);
        for (ThrusterRole const role : {ThrusterRole::k_shoulder, ThrusterRole::k_hip,
                                        ThrusterRole::k_ankle_outer, ThrusterRole::k_ankle_inner}) {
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
        EXPECT_EQ(suitGeometry(t).stow_floor_up,
                  derivedStowFloor(in.body_proportions, in.thrusters))
            << suit::name(t);
    }
}

// A12: on the light the stow floor is the pack bottom, so its stows and carriers move only with it.
TEST(SuitStowFloorTest, OnTheLightTheStowFloorIsThePackBottom) {
    SuitGeometry const& g = suitGeometry(suit::SuitType::k_light);
    EXPECT_EQ(g.stow_floor_up, bodyLandmarks(g.body_proportions).backpack_bottom);
}

TEST(DerivedCarrierArmsTest, OnlyTheSmallPairRootFollowsTheStowFloor) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        suit::WeaponCapacity const all{.sidearm = 1, .small = 1, .medium = 1, .large = 1};
        MilliMeterI32 const low = land.backpack_bottom;
        MilliMeterI32 const high = land.backpack_bottom + ((land.backpack_top - low) / 2);
        CarrierArms const a =
            derivedCarrierArms(p, all, k_any_lengths, k_any_arm_root, k_any_l, low);
        CarrierArms const b =
            derivedCarrierArms(p, all, k_any_lengths, k_any_arm_root, k_any_l, high);
        for (auto const& [arms, floor] : {std::pair{a, low}, std::pair{b, high}}) {
            EXPECT_EQ(arms.small_pair.root.up, floor) << suit::name(t);
            EXPECT_EQ(arms.small_pair.root.right, backpackHalfRightAt(p, floor)) << suit::name(t);
            EXPECT_EQ(arms.small_pair.root.forward, land.backpack_forward) << suit::name(t);
        }
        EXPECT_EQ(a.small_pair.segment_count, b.small_pair.segment_count) << suit::name(t);
        EXPECT_EQ(a.small_pair.segment_radius, b.small_pair.segment_radius) << suit::name(t);
        EXPECT_EQ(a.medium_pair, b.medium_pair) << suit::name(t);
        EXPECT_EQ(a.large_arm, b.large_arm) << suit::name(t);
    }
}

}  // namespace
}  // namespace unbound
