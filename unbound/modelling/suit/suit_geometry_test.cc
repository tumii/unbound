#include "unbound/modelling/suit/suit_geometry.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <string_view>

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

TEST(SuitAttachmentTest, BackRowSitsOnTheBackpacksBottomFaceWithinItsDepth) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        for (std::size_t i = 0; i < flamesOf(t).back; ++i) {
            ThrusterGeometry const& nozzle = thrusters[i];
            EXPECT_EQ(nozzle.center.forward, backpack.a.forward) << suit::name(t);
            EXPECT_LE(nozzle.radius, backpack.half_extents.forward) << suit::name(t);
            EXPECT_EQ(nozzle.center.up, backpack.a.up - backpack.half_extents.up) << suit::name(t);
            EXPECT_LE(absMm(nozzle.center.right) + nozzle.radius, backpack.taper_bottom_half_right)
                << suit::name(t);
        }
    }
}

// PLAN-weapon-stow-and-equip fix round 2: no back or shoulder nozzle sits on the pack's rear face
// or reaches behind it, where the stowed guns lie.
TEST(SuitAttachmentTest, NoBackOrShoulderNozzleReachesBehindThePacksRearFace) {
    for (suit::SuitType const t : k_suits) {
        BodyLandmarks const land = bodyLandmarks(suitGeometry(t).body_proportions);
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        ThrusterFlames const flames = flamesOf(t);
        for (std::size_t i = 0; i < flames.back + 2u * flames.shoulder; ++i) {
            EXPECT_GE(thrusters[i].center.forward - thrusters[i].radius, land.backpack_rear)
                << suit::name(t) << " nozzle " << i;
        }
    }
}

TEST(SuitAttachmentTest, ShoulderColumnsSitOnTheBackpacksSideFacesInwardOfTheShoulders) {
    for (suit::SuitType const t : k_suits) {
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        BodyPart const& shoulder = bodyRightPart(t, BodyPartKind::k_shoulder_joint);
        ThrusterFlames const flames = flamesOf(t);
        for (std::size_t j = 0; j < flames.shoulder; ++j) {
            ThrusterGeometry const& right = thrusters[flames.back + flames.shoulder + j];
            EXPECT_EQ(right.center.right,
                      backpackHalfRightAt(suitGeometry(t).body_proportions, right.center.up))
                << suit::name(t);
            EXPECT_EQ(right.center.forward, backpack.a.forward) << suit::name(t);
            EXPECT_LE(right.radius, backpack.half_extents.forward) << suit::name(t);
            EXPECT_LE(right.center.up + right.radius, backpack.a.up + backpack.half_extents.up)
                << suit::name(t);
            EXPECT_GE(right.center.up - right.radius, backpack.a.up - backpack.half_extents.up)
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
                                                 ? -suitGeometry(t).carriers.large_arm.root.right
                                                 : backpack.a.right;
        EXPECT_EQ(root.right, expected_right) << suit::name(t);
        EXPECT_EQ(root.forward, backpack.a.forward - backpack.half_extents.forward)
            << suit::name(t);
        EXPECT_EQ(root.up, backpack.a.up + backpack.half_extents.up) << suit::name(t);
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
              derivedThrowOffset(g.arm.root, in.eye_height));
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
        FrameOffsetMm const expected{.right = p.shoulder_half_width + 2 * (p.arm_radius * 6 / 5),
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
        FrameOffsetMm const expected{.right = p.hip_half_width + p.hip_joint_radius + k_stow_gap,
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

// --- PLAN-suit-pack-and-arms: derivedThrusters' documented relations on any proportions ---

void expectThrusterRelations(BodyProportions const& p, ThrusterFlames flames,
                             std::string_view what) {
    std::array<ThrusterGeometry, k_max_thrusters> const t = derivedThrusters(p, flames);
    BodyLandmarks const land = bodyLandmarks(p);
    std::size_t const back = flames.back;
    std::size_t const shoulder = flames.shoulder;
    std::size_t const entries = entryCount(flames);
    ASSERT_LE(entries, k_max_thrusters) << what;
    for (std::size_t i = 0; i < back; ++i) {
        ThrusterGeometry const& n = t[i];
        EXPECT_EQ(n.side, ThrusterSide::k_none) << what << " back " << i;
        EXPECT_EQ(n.flames, 1) << what << " back " << i;
        EXPECT_EQ(n.center.forward, land.backpack_forward) << what << " back " << i;
        EXPECT_LE(n.radius, p.backpack_half.forward) << what << " back " << i;
        EXPECT_EQ(n.center.up, land.backpack_bottom) << what << " back " << i;
        EXPECT_LE(absMm(n.center.right) + n.radius, p.backpack_bottom_half_right)
            << what << " back " << i;
        if (i > 0) {
            EXPECT_GT(n.center.right, t[i - 1].center.right) << what << " left to right " << i;
            EXPECT_GE(n.center.right - t[i - 1].center.right, n.radius) << what << " back " << i;
        }
        bool mirrored = false;
        for (std::size_t k = 0; k < back; ++k) {
            mirrored |= t[k].center == mirroredAcrossRight(n.center) && t[k].radius == n.radius;
        }
        EXPECT_TRUE(mirrored) << what << " back " << i << " has no mirror in the row";
    }
    for (std::size_t j = 0; j < shoulder; ++j) {
        ThrusterGeometry const& left = t[back + j];
        ThrusterGeometry const& right = t[back + shoulder + j];
        EXPECT_EQ(left.side, ThrusterSide::k_left) << what << " column " << j;
        EXPECT_EQ(right.side, ThrusterSide::k_right) << what << " column " << j;
        EXPECT_EQ(left.flames, 1) << what << " column " << j;
        EXPECT_EQ(right.flames, 1) << what << " column " << j;
        EXPECT_EQ(left.center, mirroredAcrossRight(right.center)) << what << " column " << j;
        EXPECT_EQ(left.radius, right.radius) << what << " column " << j;
        EXPECT_GT(right.center.right, 0 * mm) << what << " column " << j;
        EXPECT_EQ(right.center.right, backpackHalfRightAt(p, right.center.up))
            << what << " column " << j;
        EXPECT_EQ(right.center.forward, land.backpack_forward) << what << " column " << j;
        EXPECT_LE(right.radius, p.backpack_half.forward) << what << " column " << j;
        EXPECT_LE(right.center.up + right.radius, land.backpack_top) << what << " column " << j;
        EXPECT_GE(right.center.up - right.radius, land.backpack_bottom) << what << " column " << j;
        if (j > 0) {
            ThrusterGeometry const& above = t[back + shoulder + j - 1];
            EXPECT_EQ(right.center.forward, above.center.forward) << what << " column " << j;
            EXPECT_EQ(above.center.up - right.center.up, right.radius) << what << " column " << j;
        }
    }
    if (flames.boot > 0) {
        ThrusterGeometry const& left = t[back + (2 * shoulder)];
        ThrusterGeometry const& right = t[back + (2 * shoulder) + 1];
        EXPECT_EQ(left.side, ThrusterSide::k_down) << what;
        EXPECT_EQ(right.side, ThrusterSide::k_down) << what;
        EXPECT_EQ(left.flames, flames.boot) << what;
        EXPECT_EQ(right.flames, flames.boot) << what;
        EXPECT_EQ(right.center, mirroredAcrossRight(left.center)) << what;
        // Boots as before PLAN-suit-pack-and-arms (the \detail's boot rule).
        EXPECT_EQ(right.center.right, p.hip_half_width) << what;
        EXPECT_EQ(right.center.forward, -p.leg_radius) << what;
        EXPECT_EQ(right.center.up, (p.knee_up + p.ankle_up) / 2) << what;
        EXPECT_EQ(right.radius, p.leg_radius * 4 / 5) << what;
    }
    for (std::size_t i = entries; i < k_max_thrusters; ++i) {
        EXPECT_EQ(t[i].center, FrameOffsetMm{}) << what << " entry " << i;
        EXPECT_EQ(t[i].radius, 0 * mm) << what << " entry " << i;
        EXPECT_EQ(t[i].flames, 0) << what << " entry " << i;
    }
}

TEST(DerivedThrustersTest, EverySuitsRowFollowsTheDocumentedRelations) {
    for (suit::SuitType const t : k_suits) {
        expectThrusterRelations(suitGeometry(t).body_proportions, flamesOf(t), suit::name(t));
    }
}

TEST(DerivedThrustersTest, AnOddRowAndTwoNozzleColumnsFollowTheDocumentedRelations) {
    for (suit::SuitType const t : k_suits) {
        expectThrusterRelations(suitGeometry(t).body_proportions,
                                ThrusterFlames{.back = 3, .shoulder = 2, .boot = 0}, suit::name(t));
    }
}

TEST(DerivedThrustersTest, AnOddRowHasItsMiddleNozzleOnTheMirrorPlane) {
    std::array<ThrusterGeometry, k_max_thrusters> const t =
        derivedThrusters(suitGeometry(suit::SuitType::k_medium).body_proportions,
                         ThrusterFlames{.back = 3, .shoulder = 2, .boot = 0});
    EXPECT_EQ(t[1].center.right, 0 * mm);
}

TEST(DerivedThrustersTest, SuitThrustersIsTheRowsDerivedPrefix) {
    for (suit::SuitType const t : k_suits) {
        SuitGeometry const& g = suitGeometry(t);
        std::array<ThrusterGeometry, k_max_thrusters> const derived =
            derivedThrusters(g.body_proportions, flamesOf(t));
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(t);
        ASSERT_EQ(thrusters.size(), g.thruster_entries) << suit::name(t);
        for (std::size_t i = 0; i < thrusters.size(); ++i) {
            EXPECT_EQ(thrusters[i].center, derived[i].center) << suit::name(t) << " " << i;
            EXPECT_EQ(thrusters[i].radius, derived[i].radius) << suit::name(t) << " " << i;
            EXPECT_EQ(thrusters[i].flames, derived[i].flames) << suit::name(t) << " " << i;
            EXPECT_EQ(thrusters[i].side, derived[i].side) << suit::name(t) << " " << i;
        }
    }
}

// --- Proportions (PLAN-human-proportions), the paragraph on k_suit_geometries ---

TEST(SuitProportionsTest, HipHeightIsBetweenHalfAndFiftyFourPercentOfTheSuitHeight) {
    for (suit::SuitType const t : k_suits) {
        MilliMeterI32 const height = suit::describe(t).height;
        MilliMeterI32 const hip_up = bodyLandmarks(suitGeometry(t).body_proportions).hip_up;
        EXPECT_LE(height, 2 * hip_up) << suit::name(t);
        EXPECT_LE(100 * hip_up, 54 * height) << suit::name(t);
    }
}

TEST(SuitProportionsTest, ThighAndShinDifferByAtMostATenthOfTheLonger) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        MilliMeterI32 const thigh = bodyLandmarks(p).hip_up - p.knee_up;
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

TEST(SuitProportionsTest, ShoulderToWristIsThirtyToThirtySixPercentOfTheSuitHeight) {
    for (suit::SuitType const t : k_suits) {
        MilliMeterI32 const height = suit::describe(t).height;
        BodyProportions const& p = suitGeometry(t).body_proportions;
        MilliMeterI32 const arm = p.upper_arm_length + p.forearm_length;
        EXPECT_LE(30 * height, 100 * arm) << suit::name(t);
        EXPECT_LE(100 * arm, 36 * height) << suit::name(t);
    }
}

TEST(SuitProportionsTest, BreadthOverTheShoulderBallsIsAtMostFortyPercentOfTheSuitHeight) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_LE(100 * 2 * (p.shoulder_half_width + p.shoulder_joint_radius),
                  40 * suit::describe(t).height)
            << suit::name(t);
    }
}

TEST(SuitProportionsTest, TheTorsoNarrowsToTheWaistInsideTheShoulders) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_LT(p.hip_half_width, p.shoulder_half_width) << suit::name(t);
        EXPECT_LT(p.abdomen_half.right, p.chest_half.right) << suit::name(t);
        EXPECT_LT(p.chest_half.right, p.shoulder_half_width) << suit::name(t);
    }
}

TEST(SuitProportionsTest, TheThighsDoNotPassThroughEachOther) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_LE(p.leg_radius, p.hip_half_width) << suit::name(t);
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
        EXPECT_LT(a.shoulder_half_width, b.shoulder_half_width);
        EXPECT_LT(a.hip_half_width, b.hip_half_width);
        EXPECT_LT(a.chest_half.right, b.chest_half.right);
        EXPECT_LT(a.upper_arm_length, b.upper_arm_length);
        EXPECT_LT(a.forearm_length, b.forearm_length);
        EXPECT_LE(a.chest_half.forward, b.chest_half.forward);
        EXPECT_LE(a.arm_radius, b.arm_radius);
        EXPECT_LE(a.leg_radius, b.leg_radius);
    }
}

TEST(SuitProportionsTest, ThePredicatesRejectARowThatBreaksARelation) {
    SuitGeometry row = suitGeometry(suit::SuitType::k_medium);
    row.body_proportions.forearm_length = row.body_proportions.upper_arm_length;
    EXPECT_FALSE(detail::proportionsHold(row));
    EXPECT_TRUE(detail::proportionsGrowWithSuit(suitGeometry(suit::SuitType::k_light),
                                                suitGeometry(suit::SuitType::k_heavy)));
    EXPECT_FALSE(detail::proportionsGrowWithSuit(suitGeometry(suit::SuitType::k_heavy),
                                                 suitGeometry(suit::SuitType::k_light)));
}

// --- derivedSteepStandoff / derivedSteepStandoffs / firingSteepStandoff ---

constexpr MilliMeterI32 k_test_eye = 1600 * mm;
constexpr MilliMeterI32 k_test_held_half_up = 30 * mm;

// A body with only the fields `derivedSteepStandoff` reads set; every other field zero.
constexpr BodyProportions steepBody(MilliMeterI32 chest_forward, MilliMeterI32 head_radius) {
    BodyProportions p{};
    p.shoulder_up = 1400 * mm;
    p.chest_half.forward = chest_forward;
    p.head_radius = head_radius;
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
    return {.up = std::max(0 * mm, std::max(p.chest_half.forward, p.head_radius) + clear + lift),
            .down = std::max(0 * mm, p.chest_half.forward + clear - lift)};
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
    MilliMeterI32 const edge = p.chest_half.forward + clearOf(k_test_held_half_up);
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
    MilliMeterI32 const front = std::max(p.chest_half.forward, p.head_radius);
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
    other.chest_half.forward = p.chest_half.forward;
    other.head_radius = p.head_radius;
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

}  // namespace
}  // namespace unbound
