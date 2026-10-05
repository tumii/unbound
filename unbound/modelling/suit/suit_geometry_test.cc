#include "unbound/modelling/suit/suit_geometry.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <string_view>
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
        EXPECT_EQ(thrusters.front().role, ThrusterRole::k_main);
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

TEST(SuitAttachmentTest, LowerMainsSitUnderThePacksBottomAndRaisedMainsOnItsRearFace) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        MilliMeterI32 const rear = backpack.a.forward - backpack.half_extents.forward;
        MilliMeterI32 const bottom = backpack.a.up - backpack.half_extents.up;
        for (ThrusterGeometry const& main : suitThrusters(t)) {
            if (main.role != ThrusterRole::k_main) continue;
            if (main.center.forward == rear) continue;
            EXPECT_EQ(main.center.forward, backpack.a.forward) << suit::name(t);
            EXPECT_LE(main.center.up, bottom) << suit::name(t);
        }
    }
}

TEST(SuitAttachmentTest, ShoulderPodsSitOnThePacksCentrePlaneWithinOneRadiusOfItsTopFace) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        MilliMeterI32 const top = backpack.a.up + backpack.half_extents.up;
        int shoulder_pods = 0;
        for (ThrusterGeometry const& pod : suitThrusters(t)) {
            if (pod.role != ThrusterRole::k_shoulder && pod.role != ThrusterRole::k_shoulder_top &&
                pod.role != ThrusterRole::k_shoulder_flank) {
                continue;
            }
            ++shoulder_pods;
            EXPECT_EQ(pod.center.forward, backpack.a.forward) << suit::name(t);
            EXPECT_LE(absMm(pod.center.up - top), pod.radius) << suit::name(t);
        }
        EXPECT_GT(shoulder_pods, 0) << suit::name(t);
    }
}

TEST(SuitAttachmentTest, BootPodsLieBetweenAnkleAndKnee) {
    for (suit::SuitType const t : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        BodyPart const& shin = bodyRightPart(t, BodyPartKind::k_shin);
        int boots = 0;
        for (ThrusterGeometry const& pod : suitThrusters(t)) {
            if (pod.role != ThrusterRole::k_boot_shin && pod.role != ThrusterRole::k_boot_ankle) {
                continue;
            }
            ++boots;
            EXPECT_GT(pod.center.up, shin.b.up) << suit::name(t);
            EXPECT_LT(pod.center.up, shin.a.up) << suit::name(t);
        }
        EXPECT_GT(boots, 0) << suit::name(t);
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
        EXPECT_EQ(root.up, backpack.a.up + backpack.half_extents.up) << suit::name(t);
    }
}

TEST(MakeSuitGeometryTest, UsesBootPodsOnlyWhenTheLayoutHasThem) {
    SuitGeometry const& light = suitGeometry(suit::SuitType::k_light);
    SuitGeometryInputs in{.type = light.type,
                          .body_proportions = light.body_proportions,
                          .thrusters = {.main_pairs_per_set = 1,
                                        .raised_mains = false,
                                        .shoulder_pods_per_side = 1,
                                        .boot_pods_per_side = 0,
                                        .pod_radius = 35 * mm},
                          .firing = light.firing};
    EXPECT_EQ(makeSuitGeometry(in).thruster_entries, thrusterEntries(in.thrusters));
    in.thrusters.boot_pods_per_side = 1;
    SuitGeometry const with_boots = makeSuitGeometry(in);
    std::size_t const boots = thrusterEntries(in.thrusters) - 2u;
    EXPECT_EQ(with_boots.thruster_entries, thrusterEntries(in.thrusters));
    EXPECT_EQ(with_boots.thrusters[boots].role, ThrusterRole::k_boot_shin);
    EXPECT_EQ(with_boots.thrusters[boots + 1].role, ThrusterRole::k_boot_shin);
    EXPECT_EQ(with_boots.body, buildBody(in.body_proportions));
    EXPECT_EQ(with_boots.core_body, buildCoreBody(in.body_proportions));
    EXPECT_EQ(with_boots.eye_height, in.body_proportions.eye_up);
    EXPECT_EQ(with_boots.arm.root,
              derivedArmRoot(in.body_proportions, suit::describe(in.type).capacity));
}

// -- Carrier arms and rests (PLAN-weapon-carrier-arms) ------------------------

using Category = weapon::WeaponCategoryType;

constexpr std::array<MilliMeterI32, 3> k_any_lengths = {{230 * mm, 290 * mm, 300 * mm}};

TEST(DerivedCarrierArmsTest, PresenceFollowsEachCapacityClassIndependently) {
    BodyProportions const& p = suitGeometry(suit::SuitType::k_heavy).body_proportions;
    for (U8 small = 0; small <= 1; ++small) {
        for (U8 medium = 0; medium <= 1; ++medium) {
            for (U8 large = 0; large <= 1; ++large) {
                suit::WeaponCapacity const capacity{
                    .sidearm = 1, .small = small, .medium = medium, .large = large};
                CarrierArms const arms = derivedCarrierArms(p, capacity, k_any_lengths);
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
                        EXPECT_EQ(arm.segment_length,
                                  i < 2 ? k_any_lengths[i] : k_utility_arm_segment_lengths[0])
                            << i;
                        EXPECT_GT(arm.segment_radius, 0 * mm) << i;
                    }
                }
                // An absent carrier keeps its root.
                CarrierArms const full = derivedCarrierArms(
                    p, {.sidearm = 1, .small = 1, .medium = 1, .large = 1}, k_any_lengths);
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
            p, {.sidearm = 1, .small = 1, .medium = 1, .large = 1}, k_any_lengths);
        MilliMeterI32 const small_up = land.backpack_bottom;
        MilliMeterI32 const medium_up = land.backpack_top;
        FrameOffsetMm const small{.right = backpackHalfRightAt(p, small_up),
                                  .forward = land.backpack_forward,
                                  .up = small_up};
        FrameOffsetMm const medium{.right = backpackHalfRightAt(p, medium_up),
                                   .forward = land.backpack_forward,
                                   .up = medium_up};
        FrameOffsetMm const large{.right = -(p.backpack_half.right * 4 / 5),
                                  .forward = land.backpack_forward + p.backpack_half.forward,
                                  .up = land.backpack_top};
        EXPECT_EQ(arms.small_pair.root, small) << suit::name(t);
        EXPECT_EQ(arms.medium_pair.root, medium) << suit::name(t);
        EXPECT_EQ(arms.large_arm.root, large) << suit::name(t);
        EXPECT_LT(arms.small_pair.root.up, arms.medium_pair.root.up) << suit::name(t);
        EXPECT_LE(arms.medium_pair.root.up, arms.large_arm.root.up) << suit::name(t);
        EXPECT_GT(arms.small_pair.root.right, 0 * mm) << suit::name(t);
        EXPECT_GT(arms.medium_pair.root.right, 0 * mm) << suit::name(t);
        EXPECT_LT(arms.large_arm.root.right, 0 * mm) << suit::name(t);
    }
}

TEST(DerivedCarrierArmsTest, RadiiAreTheDocumentedFractionsOfTheUpperArmRadius) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        CarrierArms const arms = derivedCarrierArms(
            p, {.sidearm = 1, .small = 1, .medium = 1, .large = 1}, k_any_lengths);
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
                                  k_suit_geometry_inputs[toUnderlying(t)].carrier_segment_lengths))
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

TEST(DerivedArmRootTest, RecomputesFromTheDocumentedFormulaWithAndWithoutALargeCarrier) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        for (U8 large = 0; large <= 1; ++large) {
            FrameOffsetMm const root =
                derivedArmRoot(p, {.sidearm = 1, .small = 1, .medium = 1, .large = large});
            EXPECT_EQ(root.right, large > 0 ? p.backpack_half.right * 4 / 5 : 0 * mm)
                << suit::name(t);
            EXPECT_EQ(root.forward, land.backpack_rear) << suit::name(t);
            EXPECT_EQ(root.up, land.backpack_top) << suit::name(t);
        }
    }
}

TEST(SuitGeometryTest, UtilityArmRootAndRadiusAreDerivedPerSuit) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        EXPECT_EQ(g.arm.root, derivedArmRoot(g.body_proportions, suit::describe(t).capacity))
            << suit::name(t);
        EXPECT_EQ(g.arm.segment_radius, k_utility_arm_segment_radius) << suit::name(t);
    }
    EXPECT_EQ(suitGeometry(suit::SuitType::k_light).arm.root.right, 0 * mm);
    EXPECT_EQ(suitGeometry(suit::SuitType::k_medium).arm.root.right, 0 * mm);
    EXPECT_EQ(suitGeometry(suit::SuitType::k_heavy).arm.root.right,
              -suitGeometry(suit::SuitType::k_heavy).carriers.large_arm.root.right);
}

TEST(DerivedThrowOffsetTest, RecomputesFromTheDocumentedFormulaAndIsTheRowsThrowEntry) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        FrameOffsetMm const expected{.right = g.arm.root.right + k_arm_release_offset.right,
                                     .forward = g.arm.root.forward + k_arm_release_offset.forward,
                                     .up = g.arm.root.up + k_arm_release_offset.up - g.eye_height};
        EXPECT_EQ(derivedThrowOffset(g.arm.root, g.eye_height), expected) << suit::name(t);
        EXPECT_EQ(firingOffset(t, FiringMount::k_throw), expected) << suit::name(t);
    }
}

TEST(MakeSuitGeometryTest, IgnoresTheThrowInputAndDerivesCarriersAndAnchors) {
    SuitGeometryInputs in = k_suit_geometry_inputs[toUnderlying(suit::SuitType::k_medium)];
    in.firing[toUnderlying(FiringMount::k_throw)] = {
        .right = 1 * mm, .forward = 2 * mm, .up = 3 * mm};
    SuitGeometry const g = makeSuitGeometry(in);
    EXPECT_EQ(g.firing[toUnderlying(FiringMount::k_throw)],
              derivedThrowOffset(g.arm.root, in.body_proportions.eye_up));
    EXPECT_EQ(g.carriers, derivedCarrierArms(in.body_proportions, suit::describe(in.type).capacity,
                                             in.carrier_segment_lengths));
    EXPECT_EQ(g.handover, derivedHandover(in.body_proportions));
    EXPECT_EQ(g.swing, derivedSwing(in.body_proportions));
}

// --- PLAN-utility-arm-rig: the arm, release offset, hang angle, hand-over and pair lengths ---

TEST(UtilityArmGeometryTest, EverySuitHasTheShortShortLongSegmentsAndTheSharedRadius) {
    EXPECT_EQ(k_utility_arm_segment_lengths[0], 200 * mm);
    EXPECT_EQ(k_utility_arm_segment_lengths[1], 200 * mm);
    EXPECT_EQ(k_utility_arm_segment_lengths[2], 400 * mm);
    EXPECT_EQ(k_utility_arm_segment_radius, 35 * mm);
    for (suit::SuitType const t : k_suits) {
        EXPECT_EQ(suitGeometry(t).arm.segment_lengths, k_utility_arm_segment_lengths)
            << suit::name(t);
        EXPECT_EQ(suitGeometry(t).arm.segment_radius, k_utility_arm_segment_radius)
            << suit::name(t);
    }
}

TEST(UtilityArmGeometryTest, ReleaseOffsetIsTheRoundedTiltedAndLeanedFlingEnd) {
    double const tilt = 35.0 * std::numbers::pi / 180.0;
    double const lean = 10.0 * std::numbers::pi / 180.0;
    double const upper = (k_utility_arm_segment_lengths[0] + k_utility_arm_segment_lengths[1])
                             .numerical_value_in(mm);
    EXPECT_EQ(k_arm_release_offset.right.numerical_value_in(mm),
              std::lround(upper * std::sin(tilt)));
    EXPECT_EQ(k_arm_release_offset.forward.numerical_value_in(mm),
              k_utility_arm_segment_lengths[2].numerical_value_in(mm) +
                  std::lround(upper * std::cos(tilt) * std::sin(lean)));
    EXPECT_EQ(k_arm_release_offset.up.numerical_value_in(mm),
              std::lround(upper * std::cos(tilt) * std::cos(lean)));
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
        BodyLandmarks const land = bodyLandmarks(p);
        FrameOffsetMm const expected{
            .right = p.shoulder_half_width + 2 * (p.upper_arm_radius.start * 6 / 5),
            .forward = land.backpack_forward / 2,
            .up = land.chest_center_up};
        EXPECT_EQ(derivedHandover(p), expected) << suit::name(t);
        EXPECT_EQ(g.handover, expected) << suit::name(t);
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
                      g.body_proportions.backpack_half.forward + 2 * pair->segment_radius)
                << suit::name(t);
        }
        if (c.small_pair.segment_count > 0 && c.medium_pair.segment_count > 0) {
            EXPECT_LE(c.small_pair.segment_length, c.medium_pair.segment_length) << suit::name(t);
            EXPECT_LT(c.small_pair.segment_radius, c.medium_pair.segment_radius) << suit::name(t);
        }
        if (c.large_arm.segment_count > 0) {
            EXPECT_EQ(c.large_arm.segment_length, k_utility_arm_segment_lengths[0]);
            EXPECT_EQ(c.large_arm.segment_radius, k_utility_arm_segment_radius);
        }
    }
}

// --- PLAN-thruster-pods: derivedThrusters' documented relations on any proportions ---

void expectThrusterRelations(BodyProportions const& p, ThrusterLayout layout,
                             std::string_view what) {
    std::array<ThrusterGeometry, k_max_thrusters> const t = derivedThrusters(p, layout);
    BodyLandmarks const land = bodyLandmarks(p);
    MilliMeterI32 const r = layout.pod_radius;
    std::size_t const entries = thrusterEntries(layout);
    ASSERT_LE(entries, k_max_thrusters) << what;
    for (std::size_t i = 0; i < entries; i += 2) {
        EXPECT_EQ(t[i].side, ThrusterSide::k_left) << what << " entry " << i;
        EXPECT_EQ(t[i + 1].side, ThrusterSide::k_right) << what << " entry " << i;
        EXPECT_EQ(t[i].center, mirroredAcrossRight(t[i + 1].center)) << what << " entry " << i;
        EXPECT_EQ(t[i].role, t[i + 1].role) << what << " entry " << i;
        EXPECT_EQ(t[i].radius, r) << what << " entry " << i;
        EXPECT_EQ(t[i + 1].radius, r) << what << " entry " << i;
    }
    std::size_t const mains =
        std::size_t{layout.main_pairs_per_set} * (layout.raised_mains ? 2u : 1u);
    std::size_t next = 1;
    for (std::size_t k = 0; k < mains; ++k, next += 2) {
        ThrusterGeometry const& main = t[next];
        EXPECT_EQ(main.role, ThrusterRole::k_main) << what << " main " << k;
        if (k > 0) {
            EXPECT_GT(main.center.right, t[next - 2].center.right) << what << " main " << k;
        }
        bool const raised = layout.raised_mains && k % 2 == 1;
        EXPECT_EQ(main.center.forward, raised ? land.backpack_rear : land.backpack_forward)
            << what << " main " << k;
        if (raised) {
            ThrusterGeometry const& lower = t[next - 2];
            EXPECT_LT(main.center.forward, lower.center.forward) << what << " main " << k;
            EXPECT_GT(main.center.up, lower.center.up) << what << " main " << k;
        } else {
            EXPECT_LE(main.center.up, land.backpack_bottom) << what << " main " << k;
        }
    }
    if (layout.shoulder_pods_per_side == 1) {
        ThrusterGeometry const& pod = t[next];
        EXPECT_EQ(pod.role, ThrusterRole::k_shoulder) << what;
        EXPECT_EQ(pod.center, (FrameOffsetMm{.right = p.backpack_half.right + r,
                                             .forward = land.backpack_forward,
                                             .up = land.backpack_top - r}))
            << what;
        next += 2;
    } else {
        ThrusterGeometry const& top = t[next];
        ThrusterGeometry const& flank = t[next + 2];
        EXPECT_EQ(top.role, ThrusterRole::k_shoulder_top) << what;
        EXPECT_EQ(flank.role, ThrusterRole::k_shoulder_flank) << what;
        EXPECT_GT(flank.center.right, top.center.right) << what;
        EXPECT_LT(flank.center.up, top.center.up) << what;
        next += 4;
    }
    if (layout.boot_pods_per_side >= 1) {
        ThrusterGeometry const& shin = t[next];
        EXPECT_EQ(shin.role, ThrusterRole::k_boot_shin) << what;
        EXPECT_EQ(shin.center, (FrameOffsetMm{.right = p.hip_half_width,
                                              .forward = -(p.shin_radius.start + p.inflation),
                                              .up = (p.knee_up + p.ankle_up) / 2}))
            << what;
        next += 2;
    }
    if (layout.boot_pods_per_side == 2) {
        EXPECT_EQ(t[next].role, ThrusterRole::k_boot_ankle) << what;
        next += 2;
    }
    EXPECT_EQ(next - 1, entries) << what;
    for (std::size_t i = entries; i < k_max_thrusters; ++i) {
        EXPECT_EQ(t[i], ThrusterGeometry{}) << what << " entry " << i;
    }
}

TEST(DerivedThrustersTest, EverySuitsRowFollowsTheDocumentedRelations) {
    for (suit::SuitType const t : k_suits) {
        expectThrusterRelations(suitGeometry(t).body_proportions, layoutOf(t), suit::name(t));
    }
}

TEST(DerivedThrustersTest, ThreeLowerPairsAndTheRaisedLayoutFollowTheDocumentedRelations) {
    for (suit::SuitType const t : k_suits) {
        expectThrusterRelations(suitGeometry(t).body_proportions,
                                ThrusterLayout{.main_pairs_per_set = 3,
                                               .raised_mains = false,
                                               .shoulder_pods_per_side = 1,
                                               .boot_pods_per_side = 0,
                                               .pod_radius = 30 * mm},
                                suit::name(t));
        expectThrusterRelations(suitGeometry(t).body_proportions,
                                ThrusterLayout{.main_pairs_per_set = 2,
                                               .raised_mains = true,
                                               .shoulder_pods_per_side = 2,
                                               .boot_pods_per_side = 2,
                                               .pod_radius = 40 * mm},
                                suit::name(t));
    }
}

TEST(DerivedThrustersTest, SuitThrustersIsTheRowsDerivedPrefix) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        std::array<ThrusterGeometry, k_max_thrusters> const derived =
            derivedThrusters(g.body_proportions, layoutOf(t));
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

TEST(SuitProportionsTest, CapsulesTaperAndJointBallsCoverTheCapsulesEndingOnThem) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        for (TaperedRadius const r :
             {p.upper_arm_radius, p.forearm_radius, p.thigh_radius, p.shin_radius}) {
            EXPECT_LE(r.end, r.start) << suit::name(t);
        }
        EXPECT_GE(p.shoulder_joint_radius, p.upper_arm_radius.start) << suit::name(t);
        EXPECT_GE(p.elbow_joint_radius, p.upper_arm_radius.end) << suit::name(t);
        EXPECT_GE(p.elbow_joint_radius, p.forearm_radius.start) << suit::name(t);
        EXPECT_GE(p.hip_joint_radius, p.thigh_radius.start) << suit::name(t);
        EXPECT_GE(p.knee_joint_radius, p.thigh_radius.end) << suit::name(t);
        EXPECT_GE(p.knee_joint_radius, p.shin_radius.start) << suit::name(t);
        EXPECT_GE(p.ankle_joint_radius, p.shin_radius.end) << suit::name(t);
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

// --- PLAN-thruster-pods: thrusterEntries, derivedThrusters' formulas, thrusterBone ---

TEST(ThrusterEntriesTest, FollowsTheFormulaForEveryLayoutClass) {
    for (U8 const mains : {U8{1}, U8{2}, U8{3}}) {
        for (bool const raised : {false, true}) {
            for (U8 const shoulders : {U8{1}, U8{2}}) {
                for (U8 const boots : {U8{0}, U8{1}, U8{2}}) {
                    ThrusterLayout const layout{.main_pairs_per_set = mains,
                                                .raised_mains = raised,
                                                .shoulder_pods_per_side = shoulders,
                                                .boot_pods_per_side = boots,
                                                .pod_radius = 30 * mm};
                    int const expected = 2 * ((mains * (raised ? 2 : 1)) + shoulders + boots);
                    EXPECT_EQ(int{thrusterEntries(layout)}, expected)
                        << int{mains} << raised << int{shoulders} << int{boots};
                }
            }
        }
    }
}

// Every right twin's coordinates as derivedThrusters' \detail states them, every left twin its
// mirror, and a zero tail.
void expectThrusterFormulas(BodyProportions const& p, ThrusterLayout layout,
                            std::string_view what) {
    std::array<ThrusterGeometry, k_max_thrusters> const t = derivedThrusters(p, layout);
    BodyLandmarks const land = bodyLandmarks(p);
    MilliMeterI32 const r = layout.pod_radius;
    MilliMeterI32 const w = p.backpack_half.right;
    auto const right_pod = [&](FrameOffsetMm center, ThrusterRole role) {
        return ThrusterGeometry{
            .center = center, .radius = r, .side = ThrusterSide::k_right, .role = role};
    };
    std::vector<ThrusterGeometry> expected;
    int const pairs = layout.main_pairs_per_set;
    int const m = pairs * (layout.raised_mains ? 2 : 1);
    MilliMeterI32 const d = layout.raised_mains ? 4 * r / 3 : 2 * r;
    for (int k = 0; k < m; ++k) {
        bool const raised = layout.raised_mains && k % 2 == 1;
        int const j = layout.raised_mains ? k / 2 : k;
        MilliMeterI32 const lower_up = land.backpack_bottom - ((pairs - 1 - j) * (r / 2));
        expected.push_back(
            right_pod({.right = r + (k * d),
                       .forward = raised ? land.backpack_rear : land.backpack_forward,
                       .up = raised ? lower_up + r : lower_up},
                      ThrusterRole::k_main));
    }
    if (layout.shoulder_pods_per_side == 1) {
        expected.push_back(right_pod(
            {.right = w + r, .forward = land.backpack_forward, .up = land.backpack_top - r},
            ThrusterRole::k_shoulder));
    } else {
        expected.push_back(right_pod(
            {.right = w - r, .forward = land.backpack_forward, .up = land.backpack_top + (r / 2)},
            ThrusterRole::k_shoulder_top));
        expected.push_back(right_pod(
            {.right = w + r, .forward = land.backpack_forward, .up = land.backpack_top - r},
            ThrusterRole::k_shoulder_flank));
    }
    if (layout.boot_pods_per_side >= 1) {
        expected.push_back(right_pod({.right = p.hip_half_width,
                                      .forward = -(p.shin_radius.start + p.inflation),
                                      .up = (p.knee_up + p.ankle_up) / 2},
                                     ThrusterRole::k_boot_shin));
    }
    if (layout.boot_pods_per_side == 2) {
        expected.push_back(right_pod(
            {.right = p.hip_half_width +
                      std::max(p.shin_radius.start + p.inflation, p.foot_half.right + p.inflation) +
                      (r / 2),
             .forward = 0 * mm,
             .up = p.ankle_up + r},
            ThrusterRole::k_boot_ankle));
    }
    ASSERT_EQ(2 * expected.size(), std::size_t{thrusterEntries(layout)}) << what;
    for (std::size_t q = 0; q < expected.size(); ++q) {
        ThrusterGeometry left = expected[q];
        left.center = mirroredAcrossRight(left.center);
        left.side = ThrusterSide::k_left;
        EXPECT_EQ(t[2 * q], left) << what << " pair " << q;
        EXPECT_EQ(t[(2 * q) + 1], expected[q]) << what << " pair " << q;
    }
    for (std::size_t i = 2 * expected.size(); i < k_max_thrusters; ++i) {
        EXPECT_EQ(t[i], ThrusterGeometry{}) << what << " entry " << i;
    }
}

// One synthetic layout per class the test contract names (radii arbitrary but valid).
constexpr std::array<ThrusterLayout, 4> k_layout_classes = {{
    {.main_pairs_per_set = 1,
     .raised_mains = false,
     .shoulder_pods_per_side = 1,
     .boot_pods_per_side = 0,
     .pod_radius = 30 * mm},
    {.main_pairs_per_set = 2,
     .raised_mains = false,
     .shoulder_pods_per_side = 1,
     .boot_pods_per_side = 1,
     .pod_radius = 37 * mm},
    {.main_pairs_per_set = 2,
     .raised_mains = true,
     .shoulder_pods_per_side = 2,
     .boot_pods_per_side = 2,
     .pod_radius = 41 * mm},
    {.main_pairs_per_set = 3,
     .raised_mains = false,
     .shoulder_pods_per_side = 1,
     .boot_pods_per_side = 0,
     .pod_radius = 25 * mm},
}};

TEST(DerivedThrustersTest, EveryRowsEntriesFollowTheDocumentedFormulas) {
    for (suit::SuitType const t : k_suits) {
        expectThrusterFormulas(suitGeometry(t).body_proportions, layoutOf(t), suit::name(t));
    }
}

TEST(DerivedThrustersTest, EveryLayoutClassFollowsTheDocumentedFormulasAndRelations) {
    for (suit::SuitType const t : k_suits) {
        for (ThrusterLayout const& layout : k_layout_classes) {
            expectThrusterFormulas(suitGeometry(t).body_proportions, layout, suit::name(t));
            expectThrusterRelations(suitGeometry(t).body_proportions, layout, suit::name(t));
        }
    }
}

TEST(DerivedThrustersTest, WithSeveralPairsEachOuterLowerMainSitsHigherThanTheInner) {
    for (suit::SuitType const t : k_suits) {
        for (ThrusterLayout const& layout : k_layout_classes) {
            if (layout.main_pairs_per_set < 2) continue;
            std::array<ThrusterGeometry, k_max_thrusters> const pods =
                derivedThrusters(suitGeometry(t).body_proportions, layout);
            // Right twins of the lower set, inner to outer.
            std::size_t const step = layout.raised_mains ? 2 : 1;
            for (std::size_t j = 1; j < layout.main_pairs_per_set; ++j) {
                ThrusterGeometry const& outer = pods[(2 * j * step) + 1];
                ThrusterGeometry const& inner = pods[(2 * (j - 1) * step) + 1];
                EXPECT_GT(outer.center.up, inner.center.up) << suit::name(t) << " pair " << j;
                EXPECT_GT(outer.center.right, inner.center.right) << suit::name(t) << " " << j;
            }
        }
    }
}

TEST(ThrusterBoneTest, MainsAndShoulderRolesRideTheChestAndBootsTheirSidesShin) {
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        MilliMeterI32 const right = side == ThrusterSide::k_left ? -50 * mm : 50 * mm;
        auto const pod = [&](ThrusterRole role) {
            return ThrusterGeometry{.center = {.right = right, .forward = 0 * mm, .up = 300 * mm},
                                    .radius = 30 * mm,
                                    .side = side,
                                    .role = role};
        };
        for (ThrusterRole const role :
             {ThrusterRole::k_main, ThrusterRole::k_shoulder, ThrusterRole::k_shoulder_top,
              ThrusterRole::k_shoulder_flank}) {
            EXPECT_EQ(thrusterBone(pod(role)), Bone::k_chest) << static_cast<int>(role);
        }
        Bone const shin = side == ThrusterSide::k_left ? Bone::k_left_shin : Bone::k_right_shin;
        EXPECT_EQ(thrusterBone(pod(ThrusterRole::k_boot_shin)), shin);
        EXPECT_EQ(thrusterBone(pod(ThrusterRole::k_boot_ankle)), shin);
    }
}

int roleCount(std::span<ThrusterGeometry const> pods, ThrusterRole role) {
    return static_cast<int>(
        std::ranges::count_if(pods, [&](ThrusterGeometry const& g) { return g.role == role; }));
}

// Criterion 1: the role multiset per suit (the size is pinned by
// PodCountIsTwiceEachSuitsOwnThrusterCount as a relation).
TEST(SuitThrustersTest, EachSuitCarriesItsDocumentedRoles) {
    std::span<ThrusterGeometry const> const light = suitThrusters(suit::SuitType::k_light);
    EXPECT_EQ(roleCount(light, ThrusterRole::k_main) * 2, static_cast<int>(light.size()));
    EXPECT_EQ(roleCount(light, ThrusterRole::k_shoulder) * 2, static_cast<int>(light.size()));
    std::span<ThrusterGeometry const> const medium = suitThrusters(suit::SuitType::k_medium);
    EXPECT_EQ(roleCount(medium, ThrusterRole::k_main) * 2, static_cast<int>(medium.size()));
    EXPECT_EQ(roleCount(medium, ThrusterRole::k_shoulder) * 4, static_cast<int>(medium.size()));
    EXPECT_EQ(roleCount(medium, ThrusterRole::k_boot_shin) * 4, static_cast<int>(medium.size()));
    std::span<ThrusterGeometry const> const heavy = suitThrusters(suit::SuitType::k_heavy);
    EXPECT_EQ(roleCount(heavy, ThrusterRole::k_main) * 2, static_cast<int>(heavy.size()));
    for (ThrusterRole const role : {ThrusterRole::k_shoulder_top, ThrusterRole::k_shoulder_flank,
                                    ThrusterRole::k_boot_shin, ThrusterRole::k_boot_ankle}) {
        EXPECT_EQ(roleCount(heavy, role) * 8, static_cast<int>(heavy.size()));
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

TEST(SuitThrustersTest, BootPodsLieStrictlyBetweenAnkleAndKneeHeights) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        for (ThrusterGeometry const& pod : suitThrusters(t)) {
            if (pod.role != ThrusterRole::k_boot_shin && pod.role != ThrusterRole::k_boot_ankle) {
                continue;
            }
            EXPECT_GT(pod.center.up, p.ankle_up) << suit::name(t);
            EXPECT_LT(pod.center.up, p.knee_up) << suit::name(t);
        }
    }
}

}  // namespace
}  // namespace unbound
