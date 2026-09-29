#include "unbound/modelling/suit/suit_geometry.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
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

ThrusterFlames flamesOf(suit::SuitType t) { return k_suit_geometry_inputs[toUnderlying(t)].flames; }

std::size_t entryCount(ThrusterFlames flames) {
    return std::size_t{flames.back} + (2 * std::size_t{flames.shoulder}) +
           (flames.boot > 0 ? 2u : 0u);
}

TEST(SuitThrustersTest, CountsAreTheBackRowPlusBothShoulderColumnsPlusTheBoots) {
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_EQ(suitThrusters(t).size(), entryCount(flamesOf(t))) << suit::name(t);
        EXPECT_LE(suitThrusters(t).size(), k_max_thrusters) << suit::name(t);
    }
}

static_assert(suitThrusters(suit::SuitType::k_heavy).size() ==
                  suitGeometry(suit::SuitType::k_heavy).thruster_entries,
              "TablesAreConstexpr");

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

TEST(SuitThrustersTest, BackRowSitsBehindAndSideColumnsAndBootsAreMirrored) {
    for (suit::SuitType const t : k_suits) {
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        ThrusterFlames const flames = flamesOf(t);
        std::size_t const back = flames.back;
        std::size_t const shoulder = flames.shoulder;
        ASSERT_EQ(thrusters.size(), entryCount(flames)) << suit::name(t);
        for (std::size_t i = 0; i < back; ++i) {
            EXPECT_EQ(thrusters[i].side, ThrusterSide::k_none) << suit::name(t);
            EXPECT_LT(thrusters[i].center.forward, 0 * mm) << suit::name(t);
        }
        for (std::size_t j = 0; j < shoulder; ++j) {
            ThrusterGeometry const& left = thrusters[back + j];
            ThrusterGeometry const& right = thrusters[back + shoulder + j];
            EXPECT_EQ(left.side, ThrusterSide::k_left) << suit::name(t);
            EXPECT_EQ(right.side, ThrusterSide::k_right) << suit::name(t);
            EXPECT_EQ(right.center, mirroredAcrossRight(left.center)) << suit::name(t);
        }
        if (flames.boot > 0) {
            ThrusterGeometry const& left = thrusters[back + (2 * shoulder)];
            ThrusterGeometry const& right = thrusters[back + (2 * shoulder) + 1];
            EXPECT_EQ(left.side, ThrusterSide::k_down) << suit::name(t);
            EXPECT_EQ(right.side, ThrusterSide::k_down) << suit::name(t);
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

TEST(SuitAttachmentTest, BackRowSitsOnTheBackpacksBottomRearEdgeInsideTheBottomFace) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        for (std::size_t i = 0; i < flamesOf(t).back; ++i) {
            ThrusterGeometry const& nozzle = thrusters[i];
            EXPECT_EQ(nozzle.center.forward, backpack.a.forward - backpack.half_extents.forward)
                << suit::name(t);
            EXPECT_EQ(nozzle.center.up, backpack.a.up - backpack.half_extents.up) << suit::name(t);
            EXPECT_LE(absMm(nozzle.center.right) + nozzle.radius, backpack.taper_bottom_half_right)
                << suit::name(t);
        }
    }
}

TEST(SuitAttachmentTest, ShoulderColumnsSitInTheBackpacksTopCornersInwardOfTheShoulders) {
    for (suit::SuitType const t : k_suits) {
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        BodyPart const& shoulder = bodyRightPart(t, BodyPartKind::k_shoulder_joint);
        ThrusterFlames const flames = flamesOf(t);
        for (std::size_t j = 0; j < flames.shoulder; ++j) {
            ThrusterGeometry const& right = thrusters[flames.back + flames.shoulder + j];
            EXPECT_LE(absMm(right.center.right) + right.radius, backpack.half_extents.right)
                << suit::name(t);
            EXPECT_LE(right.center.up + right.radius, backpack.a.up + backpack.half_extents.up)
                << suit::name(t);
            EXPECT_LT(right.center.right, shoulder.a.right) << suit::name(t);
        }
    }
}

TEST(SuitAttachmentTest, BootThrustersLieBetweenAnkleAndKnee) {
    for (suit::SuitType const t : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        ThrusterFlames const flames = flamesOf(t);
        ASSERT_GT(flames.boot, 0) << suit::name(t);
        std::size_t const left = flames.back + (2 * std::size_t{flames.shoulder});
        ASSERT_EQ(thrusters.size(), left + 2) << suit::name(t);
        BodyPart const& shin = bodyRightPart(t, BodyPartKind::k_shin);
        EXPECT_EQ(thrusters[left].center, mirroredAcrossRight(thrusters[left + 1].center))
            << suit::name(t);
        EXPECT_GE(thrusters[left + 1].center.up, shin.b.up) << suit::name(t);
        EXPECT_LE(thrusters[left + 1].center.up, shin.a.up) << suit::name(t);
    }
}

TEST(SuitAttachmentTest, ArmRootIsOnTheBackpacksTopRearEdgeRightOfCentreOnlyWithALargeCarrier) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        FrameOffsetMm const root = suitGeometry(t).arm.root;
        MilliMeterI32 const expected_right = suit::describe(t).capacity.large > 0
                                                 ? backpack.half_extents.right / 4
                                                 : backpack.a.right;
        EXPECT_EQ(root.right, expected_right) << suit::name(t);
        EXPECT_EQ(root.forward, backpack.a.forward - backpack.half_extents.forward)
            << suit::name(t);
        EXPECT_EQ(root.up, backpack.a.up + backpack.half_extents.up) << suit::name(t);
    }
}

TEST(SuitAttachmentTest, SmallAndMediumRestsAreOnTheMirrorPlaneBehindTheBackpack) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        CarrierRests const& rests = suitGeometry(t).rests;
        EXPECT_EQ(rests.small.right, 0 * mm) << suit::name(t);
        EXPECT_EQ(rests.medium.right, 0 * mm) << suit::name(t);
        EXPECT_LT(rests.small.forward, backpack.a.forward - backpack.half_extents.forward)
            << suit::name(t);
        EXPECT_LT(rests.medium.forward, backpack.a.forward - backpack.half_extents.forward)
            << suit::name(t);
    }
}

TEST(MakeSuitGeometryTest, UsesBootThrustersOnlyWhenTheyHaveFlames) {
    SuitGeometry const& light = suitGeometry(suit::SuitType::k_light);
    SuitGeometryInputs in{.type = light.type,
                          .eye_height = light.eye_height,
                          .body_proportions = light.body_proportions,
                          .flames = {.back = 2, .shoulder = 1, .boot = 0},
                          .firing = light.firing};
    EXPECT_EQ(makeSuitGeometry(in).thruster_entries, entryCount(in.flames));
    in.flames.boot = 1;
    SuitGeometry const with_boots = makeSuitGeometry(in);
    std::size_t const boots = entryCount(in.flames) - 2;
    EXPECT_EQ(with_boots.thruster_entries, entryCount(in.flames));
    EXPECT_EQ(with_boots.thrusters[boots].side, ThrusterSide::k_down);
    EXPECT_EQ(with_boots.thrusters[boots + 1].side, ThrusterSide::k_down);
    EXPECT_EQ(with_boots.body, buildBody(in.body_proportions, in.eye_height));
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
        MilliMeterI32 const small_up = land.backpack_bottom + p.backpack_half.up * 2 / 3;
        MilliMeterI32 const medium_up = land.backpack_bottom + p.backpack_half.up * 4 / 3;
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

TEST(DerivedCarrierArmsTest, RadiiAreTheDocumentedFractionsOfTheArmRadius) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        CarrierArms const arms = derivedCarrierArms(
            p, {.sidearm = 1, .small = 1, .medium = 1, .large = 1}, k_any_lengths);
        EXPECT_EQ(arms.small_pair.segment_radius, p.arm_radius / 4) << suit::name(t);
        EXPECT_EQ(arms.medium_pair.segment_radius, p.arm_radius * 3 / 10) << suit::name(t);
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
        FrameOffsetMm const anchor{.right = 0 * mm, .forward = behind, .up = land.backpack_bottom};
        EXPECT_EQ(rests.small, anchor) << suit::name(t);
        EXPECT_EQ(rests.medium, anchor) << suit::name(t);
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
            EXPECT_EQ(root.right, large > 0 ? p.backpack_half.right / 4 : 0 * mm) << suit::name(t);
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
              suitGeometry(suit::SuitType::k_heavy).body_proportions.backpack_half.right / 4);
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

TEST(MakeSuitGeometryTest, IgnoresTheThrowInputAndDerivesCarriersAndRests) {
    SuitGeometryInputs in = k_suit_geometry_inputs[toUnderlying(suit::SuitType::k_medium)];
    in.firing[toUnderlying(FiringMount::k_throw)] = {
        .right = 1 * mm, .forward = 2 * mm, .up = 3 * mm};
    SuitGeometry const g = makeSuitGeometry(in);
    EXPECT_EQ(g.firing[toUnderlying(FiringMount::k_throw)],
              derivedThrowOffset(g.arm.root, in.eye_height));
    EXPECT_EQ(g.carriers, derivedCarrierArms(in.body_proportions, suit::describe(in.type).capacity,
                                             in.carrier_segment_lengths));
    EXPECT_EQ(g.rests, derivedCarrierRests(in.body_proportions));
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

TEST(UtilityArmGeometryTest, ReleaseOffsetIsTheRoundedTwentyDegreeFlingEnd) {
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

TEST(UtilityArmGeometryTest, IdleHangBackIsAMultipleOfFiveDegreesWithinAQuarterTurn) {
    for (suit::SuitType const t : k_suits) {
        auto const theta = suitGeometry(t).arm.idle_hang_back.numerical_value_in(deg);
        EXPECT_GE(theta, 0) << suit::name(t);
        EXPECT_LE(theta, 90) << suit::name(t);
        EXPECT_EQ(theta % 5, 0) << suit::name(t);
    }
}

TEST(DerivedHandoverTest, RecomputesFromTheDocumentedFormulaAndIsTheRowsHandover) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        BodyProportions const& p = g.body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        FrameOffsetMm const expected{.right = p.shoulder_half_width + 2 * (p.arm_radius * 6 / 5),
                                     .forward = land.backpack_forward,
                                     .up = land.abdomen_center_up};
        EXPECT_EQ(derivedHandover(p), expected) << suit::name(t);
        EXPECT_EQ(g.handover, expected) << suit::name(t);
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
            EXPECT_GE(pair->segment_length, 120 * mm) << suit::name(t);
            EXPECT_GT(pair->segment_length,
                      g.body_proportions.backpack_half.forward + 2 * pair->segment_radius)
                << suit::name(t);
        }
        if (c.small_pair.segment_count > 0 && c.medium_pair.segment_count > 0) {
            EXPECT_LT(c.small_pair.segment_length, c.medium_pair.segment_length) << suit::name(t);
            EXPECT_LT(c.small_pair.segment_radius, c.medium_pair.segment_radius) << suit::name(t);
        }
        if (c.large_arm.segment_count > 0) {
            EXPECT_EQ(c.large_arm.segment_length, k_utility_arm_segment_lengths[0]);
            EXPECT_EQ(c.large_arm.segment_radius, k_utility_arm_segment_radius);
        }
    }
}

}  // namespace
}  // namespace unbound
