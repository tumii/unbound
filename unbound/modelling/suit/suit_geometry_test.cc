#include "unbound/modelling/suit/suit_geometry.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <span>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

int sumFlames(std::span<ThrusterGeometry const> thrusters) {
    int total = 0;
    for (ThrusterGeometry const& thruster : thrusters) total += thruster.flames;
    return total;
}

TEST(SuitThrustersTest, CountsMatchTheDocumentedTable) {
    EXPECT_EQ(suitThrusters(suit::SuitType::k_light).size(), 3u);
    EXPECT_EQ(suitThrusters(suit::SuitType::k_medium).size(), 5u);
    EXPECT_EQ(suitThrusters(suit::SuitType::k_heavy).size(), 5u);
}

static_assert(suitThrusters(suit::SuitType::k_heavy).size() == 5, "TablesAreConstexpr");

TEST(SuitThrustersTest, FlameSumIsTwiceEachSuitsOwnThrusterCount) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_EQ(sumFlames(suitThrusters(suit)), 2 * suit::describe(suit).thruster_count)
            << suit::name(suit);
    }
}

TEST(SuitThrustersTest, FirstEntryIsAlwaysTheBackThruster) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(suit);
        ASSERT_FALSE(thrusters.empty());
        EXPECT_EQ(thrusters.front().side, ThrusterSide::k_none);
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

TEST(SuitThrustersTest, BackThrusterSitsBehindAndSidePairsAreMirrored) {
    for (suit::SuitType const t : k_suits) {
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        ASSERT_GE(thrusters.size(), 3u);
        EXPECT_LT(thrusters[0].center.forward, 0 * mm) << suit::name(t);
        EXPECT_EQ(thrusters[1].side, ThrusterSide::k_left) << suit::name(t);
        EXPECT_EQ(thrusters[2].side, ThrusterSide::k_right) << suit::name(t);
        EXPECT_EQ(thrusters[2].center, mirroredAcrossRight(thrusters[1].center)) << suit::name(t);
        if (thrusters.size() == 5) {
            EXPECT_EQ(thrusters[3].side, ThrusterSide::k_down) << suit::name(t);
            EXPECT_EQ(thrusters[4].side, ThrusterSide::k_down) << suit::name(t);
            EXPECT_EQ(thrusters[4].center, mirroredAcrossRight(thrusters[3].center))
                << suit::name(t);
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
        EXPECT_LT(arm.segment_radius, arm.segment_length) << suit::name(t);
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
        EXPECT_EQ(right, mirroredAcrossRight(left)) << suit::name(t);
        EXPECT_GT(hand.right, 0 * mm) << suit::name(t);
        EXPECT_LT(hand.up, 0 * mm) << suit::name(t);
        EXPECT_GT(hand.forward, 0 * mm) << suit::name(t);
        EXPECT_GT(left.up, 0 * mm) << suit::name(t);
        EXPECT_GT(left.forward, 0 * mm) << suit::name(t);
        EXPECT_LT(absMm(hand.right), radius) << suit::name(t);
        EXPECT_LT(absMm(left.right), radius) << suit::name(t);
        EXPECT_GT(firingOffset(t, FiringMount::k_throw).right, 0 * mm) << suit::name(t);
    }
}

TEST(FiringOffsetTest, HandAndShoulderMagnitudesDoNotShrinkFromLightToHeavy) {
    for (std::size_t i = 1; i < k_suits.size(); ++i) {
        for (FiringMount const m :
             {FiringMount::k_hand, FiringMount::k_left_shoulder, FiringMount::k_right_shoulder}) {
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

TEST(SuitAttachmentTest, BackThrusterSitsOnTheBackpacksBottomFaceCentre) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        FrameOffsetMm const center = suitThrusters(t)[0].center;
        EXPECT_EQ(center.right, backpack.a.right) << suit::name(t);
        EXPECT_EQ(center.forward, backpack.a.forward) << suit::name(t);
        EXPECT_EQ(center.up, backpack.a.up - backpack.half_extents.up) << suit::name(t);
    }
}

TEST(SuitAttachmentTest, ShoulderThrustersAreMirroredAtShoulderHeightBehindTheChestFront) {
    for (suit::SuitType const t : k_suits) {
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        BodyPart const& shoulder = bodyRightPart(t, BodyPartKind::k_shoulder_joint);
        BodyPart const& chest = bodyCenterPart(t, BodyPartKind::k_chest);
        EXPECT_EQ(thrusters[1].center, mirroredAcrossRight(thrusters[2].center)) << suit::name(t);
        EXPECT_EQ(thrusters[2].center.up, shoulder.a.up) << suit::name(t);
        EXPECT_EQ(thrusters[2].center.right, shoulder.a.right) << suit::name(t);
        EXPECT_LT(thrusters[2].center.forward, chest.a.forward + chest.half_extents.forward)
            << suit::name(t);
        EXPECT_LT(thrusters[2].center.forward, shoulder.a.forward) << suit::name(t);
    }
}

TEST(SuitAttachmentTest, BootThrustersLieBetweenAnkleAndKnee) {
    for (suit::SuitType const t : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        ASSERT_EQ(thrusters.size(), 5u) << suit::name(t);
        BodyPart const& shin = bodyRightPart(t, BodyPartKind::k_shin);
        EXPECT_EQ(thrusters[3].center, mirroredAcrossRight(thrusters[4].center)) << suit::name(t);
        EXPECT_GE(thrusters[4].center.up, shin.b.up) << suit::name(t);
        EXPECT_LE(thrusters[4].center.up, shin.a.up) << suit::name(t);
    }
}

TEST(SuitAttachmentTest, ArmRootIsOnTheBackpacksTopFaceRightOfCentreOnlyWithALargeCarrier) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        FrameOffsetMm const root = suitGeometry(t).arm.root;
        MilliMeterI32 const expected_right = suit::describe(t).capacity.large > 0
                                                 ? backpack.half_extents.right / 2
                                                 : backpack.a.right;
        EXPECT_EQ(root.right, expected_right) << suit::name(t);
        EXPECT_EQ(root.forward, backpack.a.forward) << suit::name(t);
        EXPECT_EQ(root.up, backpack.a.up + backpack.half_extents.up) << suit::name(t);
    }
}

TEST(SuitAttachmentTest, SmallRestIsRightAndMediumRestLeftBehindTheBackpack) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        CarrierRests const& rests = suitGeometry(t).rests;
        EXPECT_GT(rests.small.right, 0 * mm) << suit::name(t);
        EXPECT_LT(rests.medium.right, 0 * mm) << suit::name(t);
        EXPECT_LT(rests.small.forward, backpack.a.forward - backpack.half_extents.forward)
            << suit::name(t);
        EXPECT_LT(rests.medium.forward, backpack.a.forward - backpack.half_extents.forward)
            << suit::name(t);
    }
}

TEST(SuitAttachmentTest, LargeRestIsLeftOfAndAboveTheLeftShoulderJoint) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& shoulder = bodyRightPart(t, BodyPartKind::k_shoulder_joint);
        FrameOffsetMm const large = suitGeometry(t).rests.large;
        EXPECT_LT(large.right, -shoulder.a.right) << suit::name(t);
        EXPECT_GT(large.up, shoulder.a.up + shoulder.radius) << suit::name(t);
    }
}

TEST(MakeSuitGeometryTest, UsesBootThrustersOnlyWhenTheyHaveFlames) {
    SuitGeometry const& light = suitGeometry(suit::SuitType::k_light);
    SuitGeometryInputs in{.type = light.type,
                          .eye_height = light.eye_height,
                          .body_proportions = light.body_proportions,
                          .flames = {.back = 2, .shoulder = 1, .boot = 0},
                          .firing = light.firing};
    EXPECT_EQ(makeSuitGeometry(in).thruster_entries, 3);
    in.flames.boot = 1;
    SuitGeometry const with_boots = makeSuitGeometry(in);
    EXPECT_EQ(with_boots.thruster_entries, 5);
    EXPECT_EQ(with_boots.thrusters[3].side, ThrusterSide::k_down);
    EXPECT_EQ(with_boots.thrusters[4].side, ThrusterSide::k_down);
    EXPECT_EQ(with_boots.body, buildBody(in.body_proportions, in.eye_height));
    EXPECT_EQ(with_boots.arm.root,
              derivedArmRoot(in.body_proportions, suit::describe(in.type).capacity));
}

// -- Carrier arms and rests (PLAN-weapon-carrier-arms) ------------------------

using Category = weapon::WeaponCategoryType;

// The widest `weaponBoxHalfExtents(w).up` (a small or medium rest box's half width across the
// mirror plane) over every weapon whose category ranks from melee up to `category`, recomputed
// from the weapon table.
MilliMeterI32 widestUpTo(Category category) {
    MilliMeterI32 widest = 0 * mm;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        Category const c = weapon::category(w);
        if (toUnderlying(c) < toUnderlying(Category::k_melee) ||
            toUnderlying(c) > toUnderlying(category)) {
            continue;
        }
        if (weaponBoxHalfExtents(w).up > widest) widest = weaponBoxHalfExtents(w).up;
    }
    return widest;
}

TEST(MaxRestHalfWidthTest, EqualsTheWidestWeaponRankedAtMostTheCategory) {
    for (Category const c : {Category::k_side_arm, Category::k_small, Category::k_medium}) {
        EXPECT_EQ(maxRestHalfWidth(c), widestUpTo(c)) << static_cast<int>(c);
        EXPECT_GT(maxRestHalfWidth(c), 0 * mm) << static_cast<int>(c);
    }
}

TEST(MaxRestHalfWidthTest, NeverShrinksFromSideArmToSmallToMedium) {
    EXPECT_LE(maxRestHalfWidth(Category::k_side_arm), maxRestHalfWidth(Category::k_small));
    EXPECT_LE(maxRestHalfWidth(Category::k_small), maxRestHalfWidth(Category::k_medium));
}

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
                        EXPECT_EQ(arm.segment_length, k_any_lengths[i]) << i;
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

TEST(DerivedCarrierArmsTest, PairsHaveThreeSegmentsAndTheLargeArmTwo) {
    EXPECT_EQ(k_carrier_pair_segment_count, 3);
    EXPECT_EQ(k_carrier_large_segment_count, 2);
}

TEST(DerivedCarrierArmsTest, RootsFollowTheDocumentedFormulaAndOrder) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        CarrierArms const arms = derivedCarrierArms(
            p, {.sidearm = 1, .small = 1, .medium = 1, .large = 1}, k_any_lengths);
        FrameOffsetMm const small{.right = p.backpack_half.right,
                                  .forward = land.backpack_forward,
                                  .up = land.backpack_bottom + p.backpack_half.up * 2 / 3};
        FrameOffsetMm const medium{.right = p.backpack_half.right,
                                   .forward = land.backpack_forward,
                                   .up = land.backpack_bottom + p.backpack_half.up * 4 / 3};
        FrameOffsetMm const large{.right = -(p.backpack_half.right / 2),
                                  .forward = land.backpack_forward,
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

TEST(DerivedCarrierArmsTest, RadiiAreTheDocumentedFractionsOfTheArmRadius) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        CarrierArms const arms = derivedCarrierArms(
            p, {.sidearm = 1, .small = 1, .medium = 1, .large = 1}, k_any_lengths);
        EXPECT_EQ(arms.small_pair.segment_radius, p.arm_radius / 3) << suit::name(t);
        EXPECT_EQ(arms.medium_pair.segment_radius, p.arm_radius * 2 / 5) << suit::name(t);
        EXPECT_EQ(arms.large_arm.segment_radius, p.arm_radius) << suit::name(t);
        EXPECT_LT(arms.small_pair.segment_radius, arms.medium_pair.segment_radius);
        EXPECT_LT(arms.medium_pair.segment_radius, arms.large_arm.segment_radius);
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
        EXPECT_LT(g.carriers.medium_pair.root.up, g.arm.root.up) << suit::name(t);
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

TEST(DerivedCarrierRestsTest, RecomputesFromTheDocumentedFormulaForEverySuit) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        MilliMeterI32 const behind =
            land.backpack_forward - p.backpack_half.forward - k_carrier_rest_gap;
        CarrierRests const rests = derivedCarrierRests(p);
        EXPECT_EQ(rests.small,
                  (FrameOffsetMm{.right = maxRestHalfWidth(Category::k_small) + k_carrier_rest_gap,
                                 .forward = behind,
                                 .up = land.backpack_bottom}))
            << suit::name(t);
        EXPECT_EQ(
            rests.medium,
            (FrameOffsetMm{.right = -(maxRestHalfWidth(Category::k_medium) + k_carrier_rest_gap),
                           .forward = behind,
                           .up = land.backpack_bottom}))
            << suit::name(t);
        EXPECT_EQ(
            rests.large,
            (FrameOffsetMm{.right = -(p.shoulder_half_width + k_carrier_rest_gap),
                           .forward = p.shoulder_joint_radius,
                           .up = p.shoulder_up + p.shoulder_joint_radius + k_carrier_rest_gap}))
            << suit::name(t);
        EXPECT_EQ(suitGeometry(t).rests, rests) << suit::name(t);
    }
}

TEST(DerivedArmRootTest, RecomputesFromTheDocumentedFormulaWithAndWithoutALargeCarrier) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        for (U8 large = 0; large <= 1; ++large) {
            FrameOffsetMm const root =
                derivedArmRoot(p, {.sidearm = 1, .small = 1, .medium = 1, .large = large});
            EXPECT_EQ(root.right, large > 0 ? p.backpack_half.right / 2 : 0 * mm) << suit::name(t);
            EXPECT_EQ(root.forward, land.backpack_forward) << suit::name(t);
            EXPECT_EQ(root.up, land.backpack_top) << suit::name(t);
        }
    }
}

TEST(SuitGeometryTest, UtilityArmRootAndRadiusAreDerivedPerSuit) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        EXPECT_EQ(g.arm.root, derivedArmRoot(g.body_proportions, suit::describe(t).capacity))
            << suit::name(t);
        EXPECT_EQ(g.arm.segment_radius, g.body_proportions.arm_radius * 4 / 5) << suit::name(t);
    }
    EXPECT_EQ(suitGeometry(suit::SuitType::k_light).arm.root.right, 0 * mm);
    EXPECT_EQ(suitGeometry(suit::SuitType::k_medium).arm.root.right, 0 * mm);
    EXPECT_EQ(suitGeometry(suit::SuitType::k_heavy).arm.root.right,
              suitGeometry(suit::SuitType::k_heavy).body_proportions.backpack_half.right / 2);
}

TEST(DerivedThrowOffsetTest, RecomputesFromTheDocumentedFormulaAndIsTheRowsThrowEntry) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        BodyLandmarks const land = bodyLandmarks(g.body_proportions);
        MilliMeterI32 const radius = suit::describe(t).radius;
        FrameOffsetMm const expected{.right = radius + 100 * mm,
                                     .forward = land.backpack_forward,
                                     .up = land.backpack_top + 200 * mm - g.eye_height};
        EXPECT_EQ(derivedThrowOffset(g.body_proportions, g.eye_height, radius), expected)
            << suit::name(t);
        EXPECT_EQ(firingOffset(t, FiringMount::k_throw), expected) << suit::name(t);
    }
}

// Whether segment length `s` passes both documented lower bounds of `derivedArmSegmentLength`.
bool passesBothArmBounds(SuitGeometry const& g, MilliMeterI32 s) {
    BodyProportions const& p = g.body_proportions;
    FrameOffsetMm const throw_offset = firingOffset(g.type, FiringMount::k_throw);
    I64 const len = s.numerical_value_in(mm);
    I64 const human = (p.upper_arm_length + p.forearm_length).numerical_value_in(mm);
    I64 const dr = (throw_offset.right - g.arm.root.right).numerical_value_in(mm);
    I64 const df = (throw_offset.forward - g.arm.root.forward).numerical_value_in(mm);
    I64 const du = (g.eye_height + throw_offset.up - g.arm.root.up).numerical_value_in(mm);
    bool const human_bound = 3 * len >= human;
    bool const reach_bound = (27 * len) * (27 * len) >= 100 * (dr * dr + df * df + du * du);
    return human_bound && reach_bound;
}

TEST(DerivedArmSegmentLengthTest, IsTheSmallestMultipleOfTenPassingBothBounds) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        MilliMeterI32 const s = derivedArmSegmentLength(
            g.body_proportions, g.arm.root, firingOffset(t, FiringMount::k_throw), g.eye_height);
        EXPECT_EQ(g.arm.segment_length, s) << suit::name(t);
        EXPECT_EQ(s.numerical_value_in(mm) % 10, 0) << suit::name(t);
        EXPECT_TRUE(passesBothArmBounds(g, s)) << suit::name(t);
        EXPECT_FALSE(passesBothArmBounds(g, s - 10 * mm)) << suit::name(t);
    }
}

TEST(DerivedArmSegmentLengthTest, ZeroReachLeavesOnlyTheHumanArmBound) {
    BodyProportions const& p = suitGeometry(suit::SuitType::k_medium).body_proportions;
    FrameOffsetMm const root{.right = 0 * mm, .forward = 0 * mm, .up = 1000 * mm};
    FrameOffsetMm const throw_at_root{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    MilliMeterI32 const s = derivedArmSegmentLength(p, root, throw_at_root, 1000 * mm);
    I64 const human = (p.upper_arm_length + p.forearm_length).numerical_value_in(mm);
    I64 const len = s.numerical_value_in(mm);
    EXPECT_EQ(len % 10, 0);
    EXPECT_GE(3 * len, human);
    EXPECT_LT(3 * (len - 10), human);
}

TEST(MakeSuitGeometryTest, IgnoresTheThrowInputAndDerivesCarriersAndRests) {
    SuitGeometryInputs in = k_suit_geometry_inputs[toUnderlying(suit::SuitType::k_medium)];
    in.firing[toUnderlying(FiringMount::k_throw)] = {
        .right = 1 * mm, .forward = 2 * mm, .up = 3 * mm};
    SuitGeometry const g = makeSuitGeometry(in);
    EXPECT_EQ(
        g.firing[toUnderlying(FiringMount::k_throw)],
        derivedThrowOffset(in.body_proportions, in.eye_height, suit::describe(in.type).radius));
    EXPECT_EQ(g.carriers, derivedCarrierArms(in.body_proportions, suit::describe(in.type).capacity,
                                             in.carrier_segment_lengths));
    EXPECT_EQ(g.rests, derivedCarrierRests(in.body_proportions));
}

}  // namespace
}  // namespace unbound
