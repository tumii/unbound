#include "unbound/modelling/suit/suit_geometry.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <span>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"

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

TEST(IdleMountTest, IdleMountMatchesTheMountsTable) {
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_melee), IdleMount::k_left_side);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_side_arm), IdleMount::k_right_side);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_small), IdleMount::k_back);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_medium), IdleMount::k_back);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_large), IdleMount::k_left_shoulder_stowed);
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

TEST(SuitGeometryTest, IdlePositionsKeepTheirDocumentedSidesAndOrder) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        IdlePositions const& idle = suitGeometry(t).idle;
        EXPECT_EQ(idle.left_side.rear_face, mirroredAcrossRight(idle.right_side.rear_face))
            << suit::name(t);
        EXPECT_EQ(idle.left_side.back_tilt, idle.right_side.back_tilt) << suit::name(t);
        EXPECT_GT(idle.right_side.rear_face.right, p.hip_half_width + p.leg_radius)
            << suit::name(t);
        for (std::size_t i = 0; i < k_back_stack_positions; ++i) {
            EXPECT_EQ(idle.back[i].rear_face.forward, idle.back[0].rear_face.forward);
            EXPECT_EQ(idle.back[i].rear_face.up, idle.back[0].rear_face.up);
            EXPECT_EQ(idle.back[i].back_tilt, 0 * deg);
            if (i > 0) EXPECT_LT(idle.back[i - 1].rear_face.right, idle.back[i].rear_face.right);
        }
        EXPECT_LT(idle.back[0].rear_face.forward, land.backpack_forward - p.backpack_half.forward)
            << suit::name(t);
        EXPECT_GT(idle.left_shoulder_stowed.back_tilt, 0 * deg) << suit::name(t);
        EXPECT_LT(idle.left_shoulder_stowed.rear_face.right, 0 * mm) << suit::name(t);
        EXPECT_LT(idle.left_shoulder_stowed.rear_face.forward, -p.chest_half.forward)
            << suit::name(t);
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

TEST(IdleMountTest, ArmNoneAndCountFallBackToTheBackStack) {
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_arm), IdleMount::k_back);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_none), IdleMount::k_back);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_count), IdleMount::k_back);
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

TEST(SuitAttachmentTest, BackStackIsBehindTheBackpackAndSymmetric) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& backpack = bodyCenterPart(t, BodyPartKind::k_backpack);
        IdlePositions const& idle = suitGeometry(t).idle;
        for (std::size_t i = 0; i < k_back_stack_positions; ++i) {
            EXPECT_LT(idle.back[i].rear_face.forward,
                      backpack.a.forward - backpack.half_extents.forward)
                << suit::name(t) << " " << i;
            EXPECT_EQ(idle.back[i].rear_face.right,
                      -idle.back[k_back_stack_positions - 1 - i].rear_face.right)
                << suit::name(t) << " " << i;
        }
    }
}

TEST(SuitAttachmentTest, SideMountsAreOutsideTheThighAndMirrored) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& thigh = bodyRightPart(t, BodyPartKind::k_thigh);
        IdlePositions const& idle = suitGeometry(t).idle;
        EXPECT_GT(idle.right_side.rear_face.right, thigh.a.right + thigh.radius) << suit::name(t);
        EXPECT_GT(idle.right_side.rear_face.right, thigh.b.right + thigh.radius) << suit::name(t);
        EXPECT_EQ(idle.left_side.rear_face, mirroredAcrossRight(idle.right_side.rear_face))
            << suit::name(t);
    }
}

TEST(SuitAttachmentTest, StowedPositionIsLeftBehindTheChestAndTilted) {
    for (suit::SuitType const t : k_suits) {
        BodyPart const& chest = bodyCenterPart(t, BodyPartKind::k_chest);
        IdlePosition const& stowed = suitGeometry(t).idle.left_shoulder_stowed;
        EXPECT_LT(stowed.rear_face.right, 0 * mm) << suit::name(t);
        EXPECT_LT(stowed.rear_face.forward, chest.a.forward - chest.half_extents.forward)
            << suit::name(t);
        EXPECT_GT(stowed.back_tilt, 0 * deg) << suit::name(t);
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

}  // namespace
}  // namespace unbound
