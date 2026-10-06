// PLAN-skeleton-joint-tree: the bone tree (boneParent, mirroredBone), the rest joints
// (buildSkeleton, suitSkeleton) and the bones that carry each body part (bodyPartBones).
// Relations only: no joint coordinate appears as a literal.
#include "unbound/modelling/suit/skeleton.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suit_types = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::array<Bone, 5> k_center_bones = {Bone::k_pelvis, Bone::k_abdomen, Bone::k_chest,
                                                Bone::k_neck, Bone::k_head};

// One side's limb bones, root to tip.
struct SideBones {
    Bone upper_arm;
    Bone forearm;
    Bone hand;
    Bone thigh;
    Bone shin;
    Bone foot;
};

constexpr SideBones k_left_bones{Bone::k_left_upper_arm, Bone::k_left_forearm, Bone::k_left_hand,
                                 Bone::k_left_thigh,     Bone::k_left_shin,    Bone::k_left_foot};
constexpr SideBones k_right_bones{Bone::k_right_upper_arm, Bone::k_right_forearm,
                                  Bone::k_right_hand,      Bone::k_right_thigh,
                                  Bone::k_right_shin,      Bone::k_right_foot};

std::vector<Bone> allBones() {
    std::vector<Bone> bones;
    for (std::size_t i = 0; i < k_bone_count; ++i) bones.push_back(static_cast<Bone>(i));
    return bones;
}

std::vector<Bone> limbBones() {
    std::vector<Bone> bones;
    for (SideBones const& s : {k_left_bones, k_right_bones}) {
        for (Bone const b : {s.upper_arm, s.forearm, s.hand, s.thigh, s.shin, s.foot}) {
            bones.push_back(b);
        }
    }
    return bones;
}

FrameOffsetMm jointOf(Skeleton const& skeleton, Bone bone) {
    return skeleton.joint[toUnderlying(bone)];
}

bool isSegment(BodyPart const& part) { return part.shape == BodyPartShape::k_capsule; }

// Both layers of `t`'s mannequin: the drawn parts, then the core parts.
std::vector<BodyPart> bothLayers(suit::SuitType t) {
    std::vector<BodyPart> parts(suitBody(t).begin(), suitBody(t).end());
    parts.insert(parts.end(), suitCoreBody(t).begin(), suitCoreBody(t).end());
    return parts;
}

// Usable in a constant expression.
static_assert(buildSkeleton(suitGeometry(suit::SuitType::k_light).body_proportions) ==
              suitSkeleton(suit::SuitType::k_light));
static_assert(boneParent(Bone::k_pelvis) == std::nullopt);
static_assert(mirroredBone(Bone::k_left_hand) == Bone::k_right_hand);
static_assert(bodyPartBones(BodyPartKind::k_neck, BodySide::k_center) ==
              BodyPartBones{.bone = Bone::k_neck, .end_bone = Bone::k_head});

TEST(BoneTest, TheBoneCountIsTheSentinel) {
    EXPECT_EQ(k_bone_count, static_cast<std::size_t>(toUnderlying(Bone::k_count)));
    EXPECT_EQ(allBones().size(), k_center_bones.size() + limbBones().size());
}

TEST(BoneParentTest, OnlyThePelvisHasNoParent) {
    for (Bone const bone : allBones()) {
        EXPECT_EQ(boneParent(bone).has_value(), bone != Bone::k_pelvis) << static_cast<int>(bone);
    }
}

TEST(BoneParentTest, AParentAlwaysPrecedesItsChild) {
    for (Bone const bone : allBones()) {
        std::optional<Bone> const parent = boneParent(bone);
        if (!parent.has_value()) continue;
        EXPECT_LT(toUnderlying(*parent), toUnderlying(bone)) << static_cast<int>(bone);
    }
}

TEST(BoneParentTest, TheSpineRunsPelvisAbdomenChestNeckHead) {
    EXPECT_EQ(boneParent(Bone::k_abdomen), Bone::k_pelvis);
    EXPECT_EQ(boneParent(Bone::k_chest), Bone::k_abdomen);
    EXPECT_EQ(boneParent(Bone::k_neck), Bone::k_chest);
    EXPECT_EQ(boneParent(Bone::k_head), Bone::k_neck);
}

TEST(BoneParentTest, EachLimbHangsOnTheChestOrThePelvisAndChainsOnItsOwnSide) {
    for (SideBones const& s : {k_left_bones, k_right_bones}) {
        EXPECT_EQ(boneParent(s.upper_arm), Bone::k_chest);
        EXPECT_EQ(boneParent(s.forearm), s.upper_arm);
        EXPECT_EQ(boneParent(s.hand), s.forearm);
        EXPECT_EQ(boneParent(s.thigh), Bone::k_pelvis);
        EXPECT_EQ(boneParent(s.shin), s.thigh);
        EXPECT_EQ(boneParent(s.foot), s.shin);
    }
}

TEST(BoneParentTest, MirroringCommutesWithTheParentOfEveryLimbBone) {
    for (Bone const bone : limbBones()) {
        std::optional<Bone> const parent = boneParent(bone);
        std::optional<Bone> const twin_parent = boneParent(mirroredBone(bone));
        ASSERT_TRUE(parent.has_value());
        ASSERT_TRUE(twin_parent.has_value());
        EXPECT_EQ(*twin_parent, mirroredBone(*parent)) << static_cast<int>(bone);
    }
}

TEST(MirroredBoneTest, IsItsOwnInverse) {
    for (Bone const bone : allBones()) {
        EXPECT_EQ(mirroredBone(mirroredBone(bone)), bone) << static_cast<int>(bone);
    }
}

TEST(MirroredBoneTest, CentreBonesMapToThemselves) {
    for (Bone const bone : k_center_bones) {
        EXPECT_EQ(mirroredBone(bone), bone) << static_cast<int>(bone);
    }
}

TEST(MirroredBoneTest, LimbBonesSwapSides) {
    for (Bone const bone : limbBones()) {
        EXPECT_NE(mirroredBone(bone), bone) << static_cast<int>(bone);
    }
    EXPECT_EQ(mirroredBone(k_left_bones.upper_arm), k_right_bones.upper_arm);
    EXPECT_EQ(mirroredBone(k_left_bones.forearm), k_right_bones.forearm);
    EXPECT_EQ(mirroredBone(k_left_bones.hand), k_right_bones.hand);
    EXPECT_EQ(mirroredBone(k_left_bones.thigh), k_right_bones.thigh);
    EXPECT_EQ(mirroredBone(k_left_bones.shin), k_right_bones.shin);
    EXPECT_EQ(mirroredBone(k_left_bones.foot), k_right_bones.foot);
}

// The skeleton built from `t`'s own proportions.
Skeleton builtFor(suit::SuitType t) {
    SuitGeometry const& g = suitGeometry(t);
    return buildSkeleton(g.body_proportions);
}

TEST(BuildSkeletonTest, IsTheSuitTablesSkeleton) {
    for (suit::SuitType const t : k_suit_types) {
        EXPECT_EQ(builtFor(t), suitSkeleton(t)) << suit::name(t);
        EXPECT_EQ(suitGeometry(t).skeleton, suitSkeleton(t)) << suit::name(t);
    }
}

TEST(BuildSkeletonTest, CentreJointsLieOnTheVerticalAxis) {
    for (suit::SuitType const t : k_suit_types) {
        Skeleton const skeleton = builtFor(t);
        for (Bone const bone : k_center_bones) {
            EXPECT_EQ(jointOf(skeleton, bone).right, 0 * mm) << suit::name(t);
            EXPECT_EQ(jointOf(skeleton, bone).forward, 0 * mm) << suit::name(t);
        }
    }
}

TEST(BuildSkeletonTest, EveryLeftJointMirrorsItsRightTwin) {
    for (suit::SuitType const t : k_suit_types) {
        Skeleton const skeleton = builtFor(t);
        for (Bone const bone : limbBones()) {
            EXPECT_EQ(jointOf(skeleton, bone),
                      mirroredAcrossRight(jointOf(skeleton, mirroredBone(bone))))
                << suit::name(t) << " bone " << static_cast<int>(bone);
        }
    }
}

TEST(BuildSkeletonTest, CentreJointsSitAtTheirDocumentedHeights) {
    for (suit::SuitType const t : k_suit_types) {
        Skeleton const skeleton = builtFor(t);
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_EQ(jointOf(skeleton, Bone::k_pelvis).up, p.hip_up) << suit::name(t);
        EXPECT_EQ(jointOf(skeleton, Bone::k_abdomen).up, p.abdomen_joint_up) << suit::name(t);
        EXPECT_EQ(jointOf(skeleton, Bone::k_chest).up, p.chest_joint_up) << suit::name(t);
        EXPECT_EQ(jointOf(skeleton, Bone::k_neck).up, p.neck_up) << suit::name(t);
        EXPECT_EQ(jointOf(skeleton, Bone::k_head).up, p.head_joint_up) << suit::name(t);
    }
}

// A property of the suit table (`suitSkeleton`), not of `buildSkeleton` for any proportions.
TEST(SuitSkeletonTest, TheSpineRisesAndTheLegsDescend) {
    for (suit::SuitType const t : k_suit_types) {
        Skeleton const& skeleton = suitSkeleton(t);
        EXPECT_LT(jointOf(skeleton, Bone::k_pelvis).up, jointOf(skeleton, Bone::k_abdomen).up)
            << suit::name(t);
        EXPECT_LT(jointOf(skeleton, Bone::k_abdomen).up, jointOf(skeleton, Bone::k_chest).up)
            << suit::name(t);
        EXPECT_LT(jointOf(skeleton, Bone::k_chest).up, jointOf(skeleton, Bone::k_neck).up)
            << suit::name(t);
        EXPECT_LT(jointOf(skeleton, Bone::k_neck).up, jointOf(skeleton, Bone::k_head).up)
            << suit::name(t);
        for (SideBones const& s : {k_left_bones, k_right_bones}) {
            EXPECT_GT(jointOf(skeleton, s.thigh).up, jointOf(skeleton, s.shin).up) << suit::name(t);
            EXPECT_GT(jointOf(skeleton, s.shin).up, jointOf(skeleton, s.foot).up) << suit::name(t);
        }
    }
}

TEST(BuildSkeletonTest, TheArmsRestInTheReadyPose) {
    for (suit::SuitType const t : k_suit_types) {
        Skeleton const skeleton = builtFor(t);
        for (SideBones const& s : {k_left_bones, k_right_bones}) {
            EXPECT_LT(jointOf(skeleton, s.forearm).up, jointOf(skeleton, s.upper_arm).up)
                << suit::name(t);
            EXPECT_GT(jointOf(skeleton, s.hand).forward, jointOf(skeleton, s.forearm).forward)
                << suit::name(t);
        }
    }
}

TEST(BuildSkeletonTest, TheHipsSitAtThePelvisHeight) {
    for (suit::SuitType const t : k_suit_types) {
        Skeleton const skeleton = builtFor(t);
        for (SideBones const& s : {k_left_bones, k_right_bones}) {
            EXPECT_EQ(jointOf(skeleton, s.thigh).up, jointOf(skeleton, Bone::k_pelvis).up)
                << suit::name(t);
        }
    }
}

TEST(SuitSkeletonTest, EveryJointLiesBetweenTheFeetAndTheSuitsHeight) {
    for (suit::SuitType const t : k_suit_types) {
        for (Bone const bone : allBones()) {
            EXPECT_GE(jointOf(suitSkeleton(t), bone).up, 0 * mm) << suit::name(t);
            EXPECT_LE(jointOf(suitSkeleton(t), bone).up, suit::describe(t).height) << suit::name(t);
        }
    }
}

TEST(BodyPartBonesTest, ASphereEllipsoidOrBoxHangsOnOneBone) {
    for (suit::SuitType const t : k_suit_types) {
        for (BodyPart const& part : bothLayers(t)) {
            if (isSegment(part)) continue;
            BodyPartBones const bones = bodyPartBones(part.kind, part.side);
            EXPECT_EQ(bones.end_bone, bones.bone)
                << suit::name(t) << " kind " << static_cast<int>(part.kind);
        }
    }
}

TEST(BodyPartBonesTest, ASegmentRunsFromItsBonesJointToItsChildBonesJoint) {
    for (suit::SuitType const t : k_suit_types) {
        Skeleton const& skeleton = suitSkeleton(t);
        int segments = 0;
        for (BodyPart const& part : bothLayers(t)) {
            if (!isSegment(part)) continue;
            ++segments;
            BodyPartBones const bones = bodyPartBones(part.kind, part.side);
            SCOPED_TRACE(::testing::Message()
                         << suit::name(t) << " kind " << static_cast<int>(part.kind) << " side "
                         << static_cast<int>(part.side));
            EXPECT_EQ(part.a, jointOf(skeleton, bones.bone));
            EXPECT_EQ(part.b, jointOf(skeleton, bones.end_bone));
            EXPECT_EQ(boneParent(bones.end_bone), bones.bone);
        }
        EXPECT_GT(segments, 0);
    }
}

TEST(BodyPartBonesTest, EveryJointSphereSitsOnItsBonesJoint) {
    for (suit::SuitType const t : k_suit_types) {
        Skeleton const& skeleton = suitSkeleton(t);
        for (BodyPart const& part : bothLayers(t)) {
            if (part.kind != BodyPartKind::k_shoulder_joint &&
                part.kind != BodyPartKind::k_elbow_joint &&
                part.kind != BodyPartKind::k_ankle_joint &&
                part.kind != BodyPartKind::k_hip_joint && part.kind != BodyPartKind::k_knee_joint) {
                continue;
            }
            EXPECT_EQ(part.a, jointOf(skeleton, bodyPartBones(part.kind, part.side).bone))
                << suit::name(t) << " kind " << static_cast<int>(part.kind);
        }
    }
}

TEST(BodyPartBonesTest, ALeftPartsBonesMirrorItsRightTwins) {
    for (suit::SuitType const t : k_suit_types) {
        int left_parts = 0;
        for (BodyPart const& part : suitBody(t)) {
            if (part.side != BodySide::k_left) continue;
            ++left_parts;
            BodyPartBones const left = bodyPartBones(part.kind, BodySide::k_left);
            BodyPartBones const right = bodyPartBones(part.kind, BodySide::k_right);
            EXPECT_EQ(left.bone, mirroredBone(right.bone)) << static_cast<int>(part.kind);
            EXPECT_EQ(left.end_bone, mirroredBone(right.end_bone)) << static_cast<int>(part.kind);
            EXPECT_NE(left.bone, right.bone) << static_cast<int>(part.kind);
        }
        EXPECT_EQ(left_parts, static_cast<int>(k_body_side_part_count));
    }
}

TEST(BodyPartBonesTest, CentrePartsHangOnTheirDocumentedBones) {
    BodySide const c = BodySide::k_center;
    EXPECT_EQ(bodyPartBones(BodyPartKind::k_head, c), (BodyPartBones{Bone::k_head, Bone::k_head}));
    EXPECT_EQ(bodyPartBones(BodyPartKind::k_jaw, c), (BodyPartBones{Bone::k_head, Bone::k_head}));
    EXPECT_EQ(bodyPartBones(BodyPartKind::k_yoke, c),
              (BodyPartBones{Bone::k_chest, Bone::k_chest}));
    EXPECT_EQ(bodyPartBones(BodyPartKind::k_pelvis, c),
              (BodyPartBones{Bone::k_pelvis, Bone::k_pelvis}));
    EXPECT_EQ(bodyPartBones(BodyPartKind::k_neck, c), (BodyPartBones{Bone::k_neck, Bone::k_head}));
    EXPECT_EQ(bodyPartBones(BodyPartKind::k_chest, c),
              (BodyPartBones{Bone::k_chest, Bone::k_chest}));
    EXPECT_EQ(bodyPartBones(BodyPartKind::k_backpack, c),
              (BodyPartBones{Bone::k_chest, Bone::k_chest}));
    EXPECT_EQ(bodyPartBones(BodyPartKind::k_abdomen, c),
              (BodyPartBones{Bone::k_abdomen, Bone::k_abdomen}));
}

TEST(BodyPartBonesTest, SidePartsHangOnTheirDocumentedBonesOfThatSide) {
    for (auto const& [side, s] :
         {std::pair{BodySide::k_left, k_left_bones}, std::pair{BodySide::k_right, k_right_bones}}) {
        using K = BodyPartKind;
        EXPECT_EQ(bodyPartBones(K::k_shoulder_joint, side),
                  (BodyPartBones{s.upper_arm, s.upper_arm}));
        EXPECT_EQ(bodyPartBones(K::k_upper_arm, side), (BodyPartBones{s.upper_arm, s.forearm}));
        EXPECT_EQ(bodyPartBones(K::k_elbow_joint, side), (BodyPartBones{s.forearm, s.forearm}));
        EXPECT_EQ(bodyPartBones(K::k_forearm, side), (BodyPartBones{s.forearm, s.hand}));
        EXPECT_EQ(bodyPartBones(K::k_hand, side), (BodyPartBones{s.hand, s.hand}));
        EXPECT_EQ(bodyPartBones(K::k_hip_joint, side), (BodyPartBones{s.thigh, s.thigh}));
        EXPECT_EQ(bodyPartBones(K::k_thigh, side), (BodyPartBones{s.thigh, s.shin}));
        EXPECT_EQ(bodyPartBones(K::k_knee_joint, side), (BodyPartBones{s.shin, s.shin}));
        EXPECT_EQ(bodyPartBones(K::k_shin, side), (BodyPartBones{s.shin, s.foot}));
        EXPECT_EQ(bodyPartBones(K::k_ankle_joint, side), (BodyPartBones{s.foot, s.foot}));
        EXPECT_EQ(bodyPartBones(K::k_foot, side), (BodyPartBones{s.foot, s.foot}));
    }
}

// --- PLAN-mannequin-skeleton: the ready-pose arm lengths, the centre chain, partsAdjacent ---

double lengthMm(FrameOffsetMm a, FrameOffsetMm b) {
    auto const d = [](MilliMeterI32 x, MilliMeterI32 y) {
        return static_cast<double>((x - y).numerical_value_in(mm));
    };
    return std::sqrt((d(a.right, b.right) * d(a.right, b.right)) +
                     (d(a.forward, b.forward) * d(a.forward, b.forward)) +
                     (d(a.up, b.up) * d(a.up, b.up)));
}

// PLAN-joint-limits developer decision: the rest upper arm hangs abducted out from the body, its
// hanging part turned about the forward axis by the angle whose sine and cosine are
// k_rest_arm_abduction_{sin,cos}_per_mille (integer mm rounding allowed).
TEST(BuildSkeletonTest, TheRestUpperArmIsAbductedOutFromTheBody) {
    double const want = std::atan2(static_cast<double>(k_rest_arm_abduction_sin_per_mille),
                                   static_cast<double>(k_rest_arm_abduction_cos_per_mille));
    EXPECT_GT(want, 0.0);
    for (suit::SuitType const t : k_suit_types) {
        Skeleton const& skeleton = suitSkeleton(t);
        for (SideBones const& s : {k_left_bones, k_right_bones}) {
            FrameOffsetMm const shoulder = jointOf(skeleton, s.upper_arm);
            FrameOffsetMm const elbow = jointOf(skeleton, s.forearm);
            double const outward =
                static_cast<double>((elbow.right - shoulder.right).numerical_value_in(mm)) *
                (shoulder.right.numerical_value_in(mm) > 0 ? 1.0 : -1.0);
            double const down =
                static_cast<double>((shoulder.up - elbow.up).numerical_value_in(mm));
            EXPECT_GT(outward, 0.0) << suit::name(t);
            EXPECT_NEAR(std::atan2(outward, down), want, 0.005) << suit::name(t);
        }
    }
}

// The ready pose of buildSkeleton's Doxygen: the elbow `(0, L / 5, -L * 49 / 50)` from the
// shoulder, the wrist `(-F / 10, F, 0)` from the elbow (L, F the upper arm and forearm lengths).
TEST(BuildSkeletonTest, TheArmSegmentsHaveTheDocumentedReadyPoseLengths) {
    for (suit::SuitType const t : k_suit_types) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        Skeleton const skeleton = builtFor(t);
        double const l = static_cast<double>(p.upper_arm_length.numerical_value_in(mm));
        double const f = static_cast<double>(p.forearm_length.numerical_value_in(mm));
        double const upper = std::hypot(l / 5.0, l * 49.0 / 50.0);
        double const fore = std::hypot(f / 10.0, f);
        for (SideBones const& s : {k_left_bones, k_right_bones}) {
            EXPECT_NEAR(lengthMm(jointOf(skeleton, s.forearm), jointOf(skeleton, s.upper_arm)),
                        upper, 1.0)
                << suit::name(t);
            EXPECT_NEAR(lengthMm(jointOf(skeleton, s.hand), jointOf(skeleton, s.forearm)), fore,
                        1.0)
                << suit::name(t);
        }
    }
}

TEST(BuildSkeletonTest, OrderedHeightsPutEveryCentreJointStrictlyAboveItsParent) {
    BodyProportions p = suitGeometry(suit::SuitType::k_medium).body_proportions;
    p.hip_up = 700 * mm;
    p.abdomen_joint_up = 800 * mm;
    p.chest_joint_up = 1000 * mm;
    p.neck_up = 1300 * mm;
    p.head_joint_up = 1400 * mm;
    Skeleton const skeleton = buildSkeleton(p);
    for (Bone const bone : {Bone::k_abdomen, Bone::k_chest, Bone::k_neck, Bone::k_head}) {
        std::optional<Bone> const parent = boneParent(bone);
        ASSERT_TRUE(parent.has_value());
        EXPECT_GT(jointOf(skeleton, bone).up, jointOf(skeleton, *parent).up)
            << static_cast<int>(bone);
        EXPECT_EQ(jointOf(skeleton, bone).right, 0 * mm);
        EXPECT_EQ(jointOf(skeleton, bone).forward, 0 * mm);
    }
    EXPECT_EQ(jointOf(skeleton, Bone::k_pelvis).up, p.hip_up);
    EXPECT_EQ(jointOf(skeleton, Bone::k_head).up, p.head_joint_up);
}

struct KindSide {
    BodyPartKind kind;
    BodySide side;
};

// Every valid (kind, side): the centre kinds on k_center, the side kinds on both sides.
std::vector<KindSide> everyValidPart() {
    std::vector<KindSide> parts;
    for (std::size_t k = 0; k <= toUnderlying(BodyPartKind::k_foot); ++k) {
        auto const kind = static_cast<BodyPartKind>(k);
        if (k < k_body_center_part_count) {
            parts.push_back({kind, BodySide::k_center});
        } else {
            parts.push_back({kind, BodySide::k_left});
            parts.push_back({kind, BodySide::k_right});
        }
    }
    return parts;
}

BodySide mirroredSide(BodySide side) {
    if (side == BodySide::k_left) return BodySide::k_right;
    if (side == BodySide::k_right) return BodySide::k_left;
    return side;
}

TEST(PartsAdjacentTest, IsSymmetricAndTrueForEveryPartWithItself) {
    std::vector<KindSide> const parts = everyValidPart();
    for (KindSide const& x : parts) {
        EXPECT_TRUE(partsAdjacent(x.kind, x.side, x.kind, x.side)) << static_cast<int>(x.kind);
        for (KindSide const& y : parts) {
            EXPECT_EQ(partsAdjacent(x.kind, x.side, y.kind, y.side),
                      partsAdjacent(y.kind, y.side, x.kind, x.side))
                << static_cast<int>(x.kind) << " " << static_cast<int>(y.kind);
        }
    }
}

TEST(PartsAdjacentTest, MirroringBothPartsKeepsTheAnswer) {
    std::vector<KindSide> const parts = everyValidPart();
    for (KindSide const& x : parts) {
        for (KindSide const& y : parts) {
            EXPECT_EQ(partsAdjacent(x.kind, x.side, y.kind, y.side),
                      partsAdjacent(x.kind, mirroredSide(x.side), y.kind, mirroredSide(y.side)))
                << static_cast<int>(x.kind) << " " << static_cast<int>(y.kind);
        }
    }
}

TEST(PartsAdjacentTest, PartsOnTheSameOrALinkedBoneMayTouch) {
    for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
        EXPECT_TRUE(partsAdjacent(BodyPartKind::k_chest, BodySide::k_center,
                                  BodyPartKind::k_upper_arm, side));
        EXPECT_TRUE(
            partsAdjacent(BodyPartKind::k_pelvis, BodySide::k_center, BodyPartKind::k_thigh, side));
        EXPECT_TRUE(partsAdjacent(BodyPartKind::k_upper_arm, side, BodyPartKind::k_forearm, side));
        EXPECT_TRUE(partsAdjacent(BodyPartKind::k_forearm, side, BodyPartKind::k_hand, side));
        EXPECT_TRUE(partsAdjacent(BodyPartKind::k_thigh, side, BodyPartKind::k_shin, side));
    }
    EXPECT_TRUE(partsAdjacent(BodyPartKind::k_neck, BodySide::k_center, BodyPartKind::k_yoke,
                              BodySide::k_center));
    EXPECT_TRUE(partsAdjacent(BodyPartKind::k_head, BodySide::k_center, BodyPartKind::k_jaw,
                              BodySide::k_center));
}

TEST(PartsAdjacentTest, SiblingsAndDistantPartsAreNotAdjacent) {
    EXPECT_FALSE(partsAdjacent(BodyPartKind::k_thigh, BodySide::k_left, BodyPartKind::k_thigh,
                               BodySide::k_right));
    for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
        EXPECT_FALSE(partsAdjacent(BodyPartKind::k_abdomen, BodySide::k_center,
                                   BodyPartKind::k_thigh, side));
        for (BodySide const other : {BodySide::k_left, BodySide::k_right}) {
            EXPECT_FALSE(partsAdjacent(BodyPartKind::k_hand, side, BodyPartKind::k_thigh, other));
        }
    }
    EXPECT_FALSE(partsAdjacent(BodyPartKind::k_head, BodySide::k_center, BodyPartKind::k_yoke,
                               BodySide::k_center));
    EXPECT_FALSE(partsAdjacent(BodyPartKind::k_head, BodySide::k_center, BodyPartKind::k_chest,
                               BodySide::k_center));
}

// The bone rule plus the documented chest-pelvis exception (developer, O15, PLAN-body-proportions).
TEST(PartsAdjacentTest, IsTheDocumentedBoneRule) {
    auto const linked = [](Bone x, Bone y) {
        return x == y || boneParent(x) == y || boneParent(y) == x;
    };
    std::vector<KindSide> const parts = everyValidPart();
    for (KindSide const& x : parts) {
        BodyPartBones const bx = bodyPartBones(x.kind, x.side);
        for (KindSide const& y : parts) {
            BodyPartBones const by = bodyPartBones(y.kind, y.side);
            bool const expected =
                linked(bx.bone, by.bone) || linked(bx.bone, by.end_bone) ||
                linked(bx.end_bone, by.bone) || linked(bx.end_bone, by.end_bone) ||
                (x.kind == BodyPartKind::k_chest && y.kind == BodyPartKind::k_pelvis) ||
                (x.kind == BodyPartKind::k_pelvis && y.kind == BodyPartKind::k_chest);
            EXPECT_EQ(partsAdjacent(x.kind, x.side, y.kind, y.side), expected)
                << static_cast<int>(x.kind) << " " << static_cast<int>(y.kind);
        }
    }
}

}  // namespace
}  // namespace unbound
