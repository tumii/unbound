#include "unbound/modelling/suit/body.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suit_types = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

FrameOffsetMm grown(FrameOffsetMm o, MilliMeterI32 by) {
    return {.right = o.right + by, .forward = o.forward + by, .up = o.up + by};
}

TaperedRadius grown(TaperedRadius r, MilliMeterI32 by) {
    return {.start = r.start + by, .end = r.end + by};
}

TorsoBlock grown(TorsoBlock block, MilliMeterI32 by) {
    return {.top_half_right = block.top_half_right + by,
            .bottom_half_right = block.bottom_half_right + by,
            .half_forward = block.half_forward + by,
            .rounding = block.rounding,
            .bottom_half_forward = block.bottom_half_forward + by};
}

// A hand-made row: the light suit's proportions with every height raised and every size grown by
// 10 mm (roundings kept). Running the same relations over it shows the builders' rules are
// formulas, not a lookup of the suit table.
BodyProportions handMadeProportions() {
    BodyProportions p = suitGeometry(suit::SuitType::k_light).body_proportions;
    MilliMeterI32 const d = 10 * mm;
    for (MilliMeterI32* height : {&p.eye_up,
                                  &p.chin_up,
                                  &p.head_joint_up,
                                  &p.neck_up,
                                  &p.shoulder_up,
                                  &p.chest_joint_up,
                                  &p.abdomen_joint_up,
                                  &p.hip_up,
                                  &p.crotch_up,
                                  &p.knee_up,
                                  &p.ankle_up,
                                  &p.stature,
                                  &p.shoulder_half_width,
                                  &p.hip_half_width,
                                  &p.upper_arm_length,
                                  &p.forearm_length,
                                  &p.neck_radius,
                                  &p.shoulder_joint_radius,
                                  &p.elbow_joint_radius,
                                  &p.hip_joint_radius,
                                  &p.knee_joint_radius,
                                  &p.ankle_joint_radius,
                                  &p.foot_forward,
                                  &p.yoke_bottom_up,
                                  &p.backpack_bottom_up}) {
        *height += d;
    }
    p.helmet_half = grown(p.helmet_half, d);
    p.jaw_half = grown(p.jaw_half, d);
    p.yoke_half = grown(p.yoke_half, d);
    p.chest = grown(p.chest, d);
    p.abdomen = grown(p.abdomen, d);
    p.pelvis = grown(p.pelvis, d);
    p.upper_arm_radius = grown(p.upper_arm_radius, d);
    p.forearm_radius = grown(p.forearm_radius, d);
    p.thigh_radius = grown(p.thigh_radius, d);
    p.shin_radius = grown(p.shin_radius, d);
    p.hand_half = grown(p.hand_half, d);
    p.foot_half = grown(p.foot_half, d);
    p.backpack_half_forward += d;
    p.backpack_top_half_right += d;
    return p;
}

struct NamedBody {
    std::string name;
    std::array<BodyPart, k_body_part_max> parts;
    BodyProportions proportions;
    bool drawn;
};

// Every layer the relations below run over: the three suits' suitBody and suitCoreBody and the
// hand-made buildBody and buildCoreBody.
std::vector<NamedBody> allBodies() {
    std::vector<NamedBody> bodies;
    auto const copy = [](std::span<BodyPart const> body) {
        std::array<BodyPart, k_body_part_max> parts{};
        for (std::size_t i = 0; i < body.size() && i < k_body_part_max; ++i) parts[i] = body[i];
        return parts;
    };
    for (suit::SuitType const t : k_suit_types) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        bodies.push_back({.name = std::string(suit::name(t)) + " drawn",
                          .parts = copy(suitBody(t)),
                          .proportions = p,
                          .drawn = true});
        bodies.push_back({.name = std::string(suit::name(t)) + " core",
                          .parts = copy(suitCoreBody(t)),
                          .proportions = p,
                          .drawn = false});
    }
    BodyProportions const hand_made = handMadeProportions();
    bodies.push_back({.name = "hand-made drawn",
                      .parts = buildBody(hand_made),
                      .proportions = hand_made,
                      .drawn = true});
    bodies.push_back({.name = "hand-made core",
                      .parts = buildCoreBody(hand_made),
                      .proportions = hand_made,
                      .drawn = false});
    return bodies;
}

std::size_t sideIndex(BodyPartKind kind) {
    return static_cast<std::size_t>(toUnderlying(kind) -
                                    toUnderlying(BodyPartKind::k_shoulder_joint));
}

BodyPart const& center(NamedBody const& body, BodyPartKind kind) {
    return body.parts[toUnderlying(kind)];
}

BodyPart const& rightPart(NamedBody const& body, BodyPartKind kind) {
    return body.parts[k_body_center_part_count + k_body_side_part_count + sideIndex(kind)];
}

BodyPart const& leftPart(NamedBody const& body, BodyPartKind kind) {
    return body.parts[k_body_center_part_count + sideIndex(kind)];
}

FrameOffsetMm jointOf(NamedBody const& body, Bone bone) {
    return buildSkeleton(body.proportions).joint[toUnderlying(bone)];
}

TEST(BodyTest, PartCountsAddUp) {
    EXPECT_EQ(k_body_center_part_count + 2 * k_body_side_part_count, k_body_part_max);
    for (suit::SuitType const t : k_suit_types) {
        EXPECT_EQ(suitBody(t).size(), k_body_part_max) << suit::name(t);
        EXPECT_EQ(suitCoreBody(t).size(), k_body_part_max) << suit::name(t);
    }
}

TEST(BodyTest, KindsAndSidesFollowTheDocumentedOrder) {
    std::array<BodyPartKind, k_body_center_part_count> const center_kinds = {
        BodyPartKind::k_head,   BodyPartKind::k_jaw,     BodyPartKind::k_neck,
        BodyPartKind::k_yoke,   BodyPartKind::k_chest,   BodyPartKind::k_abdomen,
        BodyPartKind::k_pelvis, BodyPartKind::k_backpack};
    std::array<BodyPartKind, k_body_side_part_count> const side_kinds = {
        BodyPartKind::k_shoulder_joint, BodyPartKind::k_upper_arm,  BodyPartKind::k_elbow_joint,
        BodyPartKind::k_forearm,        BodyPartKind::k_hand,       BodyPartKind::k_hip_joint,
        BodyPartKind::k_thigh,          BodyPartKind::k_knee_joint, BodyPartKind::k_shin,
        BodyPartKind::k_ankle_joint,    BodyPartKind::k_foot};
    for (NamedBody const& body : allBodies()) {
        for (std::size_t i = 0; i < k_body_center_part_count; ++i) {
            EXPECT_EQ(body.parts[i].kind, center_kinds[i]) << body.name << " " << i;
            EXPECT_EQ(body.parts[i].side, BodySide::k_center) << body.name << " " << i;
        }
        for (std::size_t i = 0; i < k_body_side_part_count; ++i) {
            BodyPart const& left = body.parts[k_body_center_part_count + i];
            BodyPart const& right =
                body.parts[k_body_center_part_count + k_body_side_part_count + i];
            EXPECT_EQ(left.kind, side_kinds[i]) << body.name << " " << i;
            EXPECT_EQ(left.side, BodySide::k_left) << body.name << " " << i;
            EXPECT_EQ(right.kind, side_kinds[i]) << body.name << " " << i;
            EXPECT_EQ(right.side, BodySide::k_right) << body.name << " " << i;
        }
    }
}

TEST(BodyTest, ShapesFollowTheDocumentedKinds) {
    for (NamedBody const& body : allBodies()) {
        for (BodyPart const& part : body.parts) {
            BodyPartShape expected = BodyPartShape::k_sphere;
            switch (part.kind) {
                case BodyPartKind::k_head:
                case BodyPartKind::k_hand:
                    expected = BodyPartShape::k_ellipsoid;
                    break;
                case BodyPartKind::k_neck:
                case BodyPartKind::k_upper_arm:
                case BodyPartKind::k_forearm:
                case BodyPartKind::k_thigh:
                case BodyPartKind::k_shin:
                    expected = BodyPartShape::k_capsule;
                    break;
                case BodyPartKind::k_jaw:
                case BodyPartKind::k_yoke:
                case BodyPartKind::k_chest:
                case BodyPartKind::k_abdomen:
                case BodyPartKind::k_pelvis:
                case BodyPartKind::k_backpack:
                case BodyPartKind::k_foot:
                    expected = BodyPartShape::k_box;
                    break;
                case BodyPartKind::k_shoulder_joint:
                case BodyPartKind::k_elbow_joint:
                case BodyPartKind::k_hip_joint:
                case BodyPartKind::k_knee_joint:
                case BodyPartKind::k_ankle_joint:
                    break;
            }
            EXPECT_EQ(part.shape, expected) << body.name << " kind " << static_cast<int>(part.kind);
        }
    }
}

TEST(BodyTest, LeftPartsMirrorTheirRightCounterparts) {
    for (NamedBody const& body : allBodies()) {
        for (std::size_t i = 0; i < k_body_side_part_count; ++i) {
            BodyPart const& left = body.parts[k_body_center_part_count + i];
            BodyPart const& right =
                body.parts[k_body_center_part_count + k_body_side_part_count + i];
            EXPECT_EQ(left.a, mirroredAcrossRight(right.a)) << body.name << " " << i;
            EXPECT_EQ(left.b, mirroredAcrossRight(right.b)) << body.name << " " << i;
            EXPECT_EQ(left.shape, right.shape) << body.name << " " << i;
            EXPECT_EQ(left.radius, right.radius) << body.name << " " << i;
            EXPECT_EQ(left.end_radius, right.end_radius) << body.name << " " << i;
            EXPECT_EQ(left.half_extents, right.half_extents) << body.name << " " << i;
            EXPECT_EQ(left.taper_bottom_half_right, right.taper_bottom_half_right)
                << body.name << " " << i;
            EXPECT_EQ(left.rounding, right.rounding) << body.name << " " << i;
        }
    }
}

TEST(BodyTest, CenterPartsLieOnTheMirrorPlane) {
    for (NamedBody const& body : allBodies()) {
        for (std::size_t i = 0; i < k_body_center_part_count; ++i) {
            EXPECT_EQ(body.parts[i].a.right, 0 * mm) << body.name << " " << i;
            EXPECT_EQ(body.parts[i].b.right, 0 * mm) << body.name << " " << i;
        }
    }
}

TEST(BodyTest, FootSolesRestOnTheGroundDrawnAndOnTheInflationCore) {
    for (NamedBody const& body : allBodies()) {
        MilliMeterI32 const sole = body.drawn ? 0 * mm : body.proportions.inflation;
        for (BodyPart const* foot :
             {&leftPart(body, BodyPartKind::k_foot), &rightPart(body, BodyPartKind::k_foot)}) {
            EXPECT_EQ(foot->shape, BodyPartShape::k_box) << body.name;
            EXPECT_EQ(foot->a.up - foot->half_extents.up, sole) << body.name;
        }
    }
}

TEST(BodyTest, TheDrawnHelmetTopIsTheFullStatureAndTheCoreTopTheCoreVertex) {
    for (NamedBody const& body : allBodies()) {
        BodyProportions const& p = body.proportions;
        BodyPart const& head = center(body, BodyPartKind::k_head);
        EXPECT_EQ(head.shape, BodyPartShape::k_ellipsoid) << body.name;
        EXPECT_EQ(head.a.right, 0 * mm) << body.name;
        MilliMeterI32 const top = p.inflation + p.stature + (body.drawn ? p.inflation : 0 * mm);
        EXPECT_EQ(head.a.up + head.half_extents.up, top) << body.name;
    }
}

TEST(SuitBodyTest, TheDrawnHeadTopIsTheSuitHeight) {
    for (suit::SuitType const t : k_suit_types) {
        BodyPart const& head = suitBody(t)[toUnderlying(BodyPartKind::k_head)];
        EXPECT_EQ(head.a.up + head.half_extents.up, suit::describe(t).height) << suit::name(t);
    }
}

TEST(BodyTest, EveryPartUsesOnlyItsShapesFields) {
    FrameOffsetMm const zero{};
    for (NamedBody const& body : allBodies()) {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            BodyPart const& part = body.parts[i];
            switch (part.shape) {
                case BodyPartShape::k_sphere:
                    EXPECT_GT(part.radius, 0 * mm) << body.name << " " << i;
                    EXPECT_EQ(part.end_radius, 0 * mm) << body.name << " " << i;
                    EXPECT_EQ(part.half_extents, zero) << body.name << " " << i;
                    break;
                case BodyPartShape::k_capsule:
                    EXPECT_GT(part.radius, 0 * mm) << body.name << " " << i;
                    EXPECT_GT(part.end_radius, 0 * mm) << body.name << " " << i;
                    EXPECT_LE(part.end_radius, part.radius) << body.name << " " << i;
                    EXPECT_EQ(part.half_extents, zero) << body.name << " " << i;
                    EXPECT_NE(part.a, part.b) << body.name << " " << i;
                    break;
                case BodyPartShape::k_ellipsoid:
                case BodyPartShape::k_box:
                    EXPECT_EQ(part.radius, 0 * mm) << body.name << " " << i;
                    EXPECT_EQ(part.end_radius, 0 * mm) << body.name << " " << i;
                    EXPECT_GT(part.half_extents.right, 0 * mm) << body.name << " " << i;
                    EXPECT_GT(part.half_extents.forward, 0 * mm) << body.name << " " << i;
                    EXPECT_GT(part.half_extents.up, 0 * mm) << body.name << " " << i;
                    break;
            }
            if (part.shape != BodyPartShape::k_box) {
                EXPECT_EQ(part.taper_bottom_half_right, 0 * mm) << body.name << " " << i;
                EXPECT_EQ(part.rounding, 0 * mm) << body.name << " " << i;
            }
            if (part.shape != BodyPartShape::k_capsule) {
                EXPECT_EQ(part.b, zero) << body.name << " " << i;
            }
        }
    }
}

TEST(BodyTest, ArmsHoldTheReadyPoseWithTheHandAheadOfTheWrist) {
    for (NamedBody const& body : allBodies()) {
        BodyPart const& shoulder = rightPart(body, BodyPartKind::k_shoulder_joint);
        BodyPart const& elbow = rightPart(body, BodyPartKind::k_elbow_joint);
        BodyPart const& upper = rightPart(body, BodyPartKind::k_upper_arm);
        BodyPart const& forearm = rightPart(body, BodyPartKind::k_forearm);
        BodyPart const& hand = rightPart(body, BodyPartKind::k_hand);
        FrameOffsetMm const wrist = jointOf(body, Bone::k_right_hand);
        EXPECT_LT(elbow.a.up, shoulder.a.up) << body.name;
        EXPECT_GT(wrist.forward, elbow.a.forward) << body.name;
        EXPECT_EQ(wrist.up, elbow.a.up) << body.name;
        EXPECT_EQ(upper.a, shoulder.a) << body.name;
        EXPECT_EQ(upper.b, elbow.a) << body.name;
        EXPECT_EQ(forearm.a, elbow.a) << body.name;
        EXPECT_EQ(forearm.b, wrist) << body.name;
        FrameOffsetMm const palm{
            .right = wrist.right,
            .forward = wrist.forward + buildHand(body.proportions).wrist_to_palm,
            .up = wrist.up};
        EXPECT_EQ(hand.a, palm) << body.name;
    }
}

TEST(BodyTest, NeckRunsFromTheNeckJointIntoTheHead) {
    for (NamedBody const& body : allBodies()) {
        BodyPart const& neck = center(body, BodyPartKind::k_neck);
        BodyPart const& head = center(body, BodyPartKind::k_head);
        EXPECT_EQ(neck.a, jointOf(body, Bone::k_neck)) << body.name;
        EXPECT_EQ(neck.b, jointOf(body, Bone::k_head)) << body.name;
        EXPECT_EQ(neck.radius, neck.end_radius) << body.name;
        auto const share = [](MilliMeterI32 offset, MilliMeterI32 half) {
            double const ratio = static_cast<double>(offset.numerical_value_in(mm)) /
                                 static_cast<double>(half.numerical_value_in(mm));
            return ratio * ratio;
        };
        double const inside = share(neck.b.right - head.a.right, head.half_extents.right) +
                              share(neck.b.forward - head.a.forward, head.half_extents.forward) +
                              share(neck.b.up - head.a.up, head.half_extents.up);
        EXPECT_LT(inside, 1.0) << body.name;
    }
}

TEST(BodyTest, LegSegmentsStartAndEndAtTheirJoints) {
    for (NamedBody const& body : allBodies()) {
        EXPECT_EQ(rightPart(body, BodyPartKind::k_thigh).a,
                  rightPart(body, BodyPartKind::k_hip_joint).a)
            << body.name;
        EXPECT_EQ(rightPart(body, BodyPartKind::k_thigh).b,
                  rightPart(body, BodyPartKind::k_knee_joint).a)
            << body.name;
        EXPECT_EQ(rightPart(body, BodyPartKind::k_shin).a,
                  rightPart(body, BodyPartKind::k_knee_joint).a)
            << body.name;
        EXPECT_EQ(rightPart(body, BodyPartKind::k_shin).b,
                  rightPart(body, BodyPartKind::k_ankle_joint).a)
            << body.name;
    }
}

/// Odd spans included: the hand-made row with the chest joint raised 1 mm changes the parity of
/// the chest's and the abdomen's spans. The abdomen and the pelvis reach their rounding into the
/// block above (the telescoping torso).
TEST(BodyTest, TorsoBlocksSpanTheirJointHeights) {
    BodyProportions odd = handMadeProportions();
    odd.chest_joint_up += 1 * mm;
    std::vector<BodyProportions> rows = {handMadeProportions(), odd};
    for (suit::SuitType const t : k_suit_types) rows.push_back(suitGeometry(t).body_proportions);
    for (BodyProportions const& p : rows) {
        BodyLandmarks const land = bodyLandmarks(p);
        std::array<BodyPart, k_body_part_max> const body = buildCoreBody(p);
        BodyPart const& chest = body[toUnderlying(BodyPartKind::k_chest)];
        BodyPart const& abdomen = body[toUnderlying(BodyPartKind::k_abdomen)];
        BodyPart const& pelvis = body[toUnderlying(BodyPartKind::k_pelvis)];
        BodyPart const& backpack = body[toUnderlying(BodyPartKind::k_backpack)];
        auto const spans = [](BodyPart const& part, MilliMeterI32 bottom, MilliMeterI32 top) {
            EXPECT_EQ(part.half_extents.up, (top - bottom + 1 * mm) / 2);
            EXPECT_EQ(part.a.up, (bottom + top) / 2);
            EXPECT_EQ(part.a.up + part.half_extents.up, top);
            EXPECT_LE(part.a.up - part.half_extents.up, bottom);
        };
        auto const meet = [](BodyPart const& lower, BodyPart const& upper,
                             MilliMeterI32 extension) {
            MilliMeterI32 const overlap =
                (lower.a.up + lower.half_extents.up) - (upper.a.up - upper.half_extents.up);
            EXPECT_GE(overlap, extension);
            EXPECT_LE(overlap, extension + 1 * mm);
        };
        spans(chest, p.chest_joint_up, p.shoulder_up);
        spans(abdomen, p.abdomen_joint_up,
              p.chest_joint_up + p.chest.rounding + p.abdomen.rounding);
        spans(pelvis, p.crotch_up, p.abdomen_joint_up + p.abdomen.rounding + p.pelvis.rounding);
        meet(pelvis, abdomen, p.abdomen.rounding + p.pelvis.rounding);
        meet(abdomen, chest, p.chest.rounding + p.abdomen.rounding);
        EXPECT_EQ(chest.a.up, land.chest_center_up);
        EXPECT_EQ(backpack.a.forward, land.backpack_forward);
        EXPECT_EQ(backpack.a.up - backpack.half_extents.up, land.backpack_bottom);
        EXPECT_LE(backpack.a.up + backpack.half_extents.up, land.backpack_top);
        EXPECT_GE(backpack.a.up + backpack.half_extents.up, land.backpack_top - 1 * mm);
    }
}

TEST(BodyTest, BuildBodyFollowsItsProportions) {
    EXPECT_NE(buildBody(handMadeProportions()), suitGeometry(suit::SuitType::k_light).body);
    EXPECT_NE(buildCoreBody(handMadeProportions()),
              suitGeometry(suit::SuitType::k_light).core_body);
}

TEST(BodyTest, TheDrawnLayerIsTheCoreInflatedByDrawnInflation) {
    for (BodyProportions const& p :
         {handMadeProportions(), suitGeometry(suit::SuitType::k_light).body_proportions,
          suitGeometry(suit::SuitType::k_medium).body_proportions,
          suitGeometry(suit::SuitType::k_heavy).body_proportions}) {
        std::array<BodyPart, k_body_part_max> const core = buildCoreBody(p);
        std::array<BodyPart, k_body_part_max> const drawn = buildBody(p);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core[i].kind == BodyPartKind::k_backpack) {
                EXPECT_EQ(drawn[i], core[i]) << i;
            } else {
                EXPECT_EQ(drawn[i],
                          inflatedPart(core[i], drawnInflation(core[i].kind, p.inflation)))
                    << i;
            }
        }
    }
}

TEST(DrawnInflationTest, HelmetAndFeetFullBackpackNoneEveryOtherKindHalf) {
    for (MilliMeterI32 const inflation : {0 * mm, 1 * mm, 7 * mm, 20 * mm}) {
        for (BodyPart const& part : buildCoreBody(handMadeProportions())) {
            BodyPartKind const kind = part.kind;
            MilliMeterI32 const drawn = drawnInflation(kind, inflation);
            if (kind == BodyPartKind::k_head || kind == BodyPartKind::k_foot) {
                EXPECT_EQ(drawn, inflation);
            } else if (kind == BodyPartKind::k_backpack) {
                EXPECT_EQ(drawn, 0 * mm);
            } else {
                EXPECT_EQ(drawn, inflation / 2);
            }
            EXPECT_LE(drawn, inflation);
        }
    }
}

TEST(EnvelopePartTest, IsTheFullInflationExceptTheUntouchedBackpack) {
    for (BodyProportions const& p :
         {handMadeProportions(), suitGeometry(suit::SuitType::k_heavy).body_proportions}) {
        for (BodyPart const& part : buildCoreBody(p)) {
            BodyPart const env = envelopePart(part, p.inflation);
            EXPECT_EQ(env, part.kind == BodyPartKind::k_backpack ? part
                                                                 : inflatedPart(part, p.inflation));
        }
    }
}

TEST(EnvelopePartTest, ContainsTheDrawnPart) {
    for (BodyProportions const& p :
         {handMadeProportions(), suitGeometry(suit::SuitType::k_light).body_proportions,
          suitGeometry(suit::SuitType::k_heavy).body_proportions}) {
        std::array<BodyPart, k_body_part_max> const core = buildCoreBody(p);
        std::array<BodyPart, k_body_part_max> const drawn = buildBody(p);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            BodyPart const env = envelopePart(core[i], p.inflation);
            MilliMeterI32 const extra = p.inflation - drawnInflation(core[i].kind, p.inflation);
            if (core[i].kind == BodyPartKind::k_backpack) {
                EXPECT_EQ(env, drawn[i]) << i;
            } else {
                EXPECT_EQ(env, inflatedPart(drawn[i], extra)) << i;
            }
        }
    }
}

TEST(SuitBodyTest, IsTheBodyBuiltFromTheRowsProportions) {
    for (suit::SuitType const t : k_suit_types) {
        SuitGeometry const& row = suitGeometry(t);
        std::array<BodyPart, k_body_part_max> const built = buildBody(row.body_proportions);
        std::array<BodyPart, k_body_part_max> const core = buildCoreBody(row.body_proportions);
        std::span<BodyPart const> const body = suitBody(t);
        std::span<BodyPart const> const core_body = suitCoreBody(t);
        ASSERT_EQ(body.size(), built.size());
        ASSERT_EQ(core_body.size(), core.size());
        for (std::size_t i = 0; i < built.size(); ++i) {
            EXPECT_EQ(body[i], built[i]) << i;
            EXPECT_EQ(core_body[i], core[i]) << i;
        }
    }
}

TEST(SuitBodyTest, EveryDrawnPartExceptForearmsAndHandsStaysWithinTheCapsuleRadius) {
    auto const magnitude = [](MilliMeterI32 v) { return v < 0 * mm ? -v : v; };
    for (suit::SuitType const t : k_suit_types) {
        MilliMeterI32 const radius = suit::describe(t).radius;
        for (BodyPart const& part : suitBody(t)) {
            if (part.kind == BodyPartKind::k_forearm || part.kind == BodyPartKind::k_hand) continue;
            struct Point {
                FrameOffsetMm at;
                MilliMeterI32 right;
                MilliMeterI32 forward;
            };
            std::vector<Point> points;
            switch (part.shape) {
                case BodyPartShape::k_sphere:
                    points.push_back({part.a, part.radius, part.radius});
                    break;
                case BodyPartShape::k_capsule:
                    points.push_back({part.a, part.radius, part.radius});
                    points.push_back({part.b, part.end_radius, part.end_radius});
                    break;
                case BodyPartShape::k_ellipsoid:
                    points.push_back({part.a, part.half_extents.right, part.half_extents.forward});
                    break;
                case BodyPartShape::k_box:
                    points.push_back(
                        {part.a, std::max(part.half_extents.right, part.taper_bottom_half_right),
                         part.half_extents.forward});
                    break;
            }
            for (Point const& point : points) {
                EXPECT_LE(magnitude(point.at.right) + point.right, radius)
                    << suit::name(t) << " kind " << static_cast<int>(part.kind);
                EXPECT_LE(magnitude(point.at.forward) + point.forward, radius)
                    << suit::name(t) << " kind " << static_cast<int>(part.kind);
            }
        }
    }
}

TEST(SuitBodyTest, BackpackSitsBehindTheChest) {
    for (suit::SuitType const t : k_suit_types) {
        std::span<BodyPart const> const body = suitBody(t);
        BodyPart const& chest = body[toUnderlying(BodyPartKind::k_chest)];
        BodyPart const& backpack = body[toUnderlying(BodyPartKind::k_backpack)];
        EXPECT_LT(backpack.a.forward, chest.a.forward) << suit::name(t);
        EXPECT_LE(backpack.a.forward + backpack.half_extents.forward,
                  chest.a.forward - chest.half_extents.forward + 25 * mm)
            << suit::name(t);
    }
}

// --- The tapered backpack ---

TEST(BodyTest, BackpackRearIsTheBackpacksRearFacePlane) {
    BodyProportions const p = handMadeProportions();
    BodyLandmarks const land = bodyLandmarks(p);
    BodyPart const& backpack = buildBody(p)[toUnderlying(BodyPartKind::k_backpack)];
    EXPECT_EQ(land.backpack_rear, backpack.a.forward - backpack.half_extents.forward);
    for (suit::SuitType const t : k_suit_types) {
        BodyProportions const& q = suitGeometry(t).body_proportions;
        BodyPart const& pack = suitBody(t)[toUnderlying(BodyPartKind::k_backpack)];
        EXPECT_EQ(bodyLandmarks(q).backpack_rear, pack.a.forward - pack.half_extents.forward)
            << suit::name(t);
    }
}

// The slim rounded slab, identical in the core and drawn layers.
TEST(BodyTest, TheBackpackIsTheRoundedSlabFromItsBottomUpToTheYokeTaperedToItsBottomHalfWidth) {
    std::vector<std::pair<std::string, BodyProportions>> rows = {
        {"hand-made", handMadeProportions()}};
    for (suit::SuitType const t : k_suit_types) {
        rows.emplace_back(std::string(suit::name(t)), suitGeometry(t).body_proportions);
    }
    for (auto const& [name, p] : rows) {
        BodyLandmarks const land = bodyLandmarks(p);
        BodyPart const& part = buildCoreBody(p)[toUnderlying(BodyPartKind::k_backpack)];
        EXPECT_EQ(part.shape, BodyPartShape::k_box) << name;
        EXPECT_EQ(part.a, (FrameOffsetMm{.right = 0 * mm,
                                         .forward = land.backpack_forward,
                                         .up = land.backpack_center_up}))
            << name;
        EXPECT_EQ(part.half_extents,
                  (FrameOffsetMm{.right = p.backpack_top_half_right,
                                 .forward = p.backpack_half_forward,
                                 .up = (land.backpack_top - land.backpack_bottom) / 2}))
            << name;
        EXPECT_EQ(part.taper_bottom_half_right, p.backpack_bottom_half_right) << name;
        EXPECT_EQ(part.rounding, p.backpack_rounding) << name;
        EXPECT_EQ(buildBody(p)[toUnderlying(BodyPartKind::k_backpack)], part) << name;
    }
}

// The slab's faces: its bottom on `backpack_bottom_up`, its front on the drawn lower back
// (`waist_back`), its top at most at `yoke_bottom_up` (the half height truncates), narrower at the
// bottom than at the top, rounded but thinner than deep enough to hold its rounding.
TEST(SuitBodyTest, ThePacksFacesSitOnItsLandmarks) {
    for (suit::SuitType const t : k_suit_types) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        BodyPart const& pack = suitBody(t)[toUnderlying(BodyPartKind::k_backpack)];
        EXPECT_EQ(pack.a.up - pack.half_extents.up, p.backpack_bottom_up) << suit::name(t);
        EXPECT_EQ(pack.a.forward + pack.half_extents.forward, land.waist_back) << suit::name(t);
        EXPECT_LE(pack.a.up + pack.half_extents.up, p.yoke_bottom_up) << suit::name(t);
        EXPECT_GE(pack.a.up + pack.half_extents.up, p.yoke_bottom_up - 1 * mm) << suit::name(t);
        EXPECT_LT(pack.taper_bottom_half_right, pack.half_extents.right) << suit::name(t);
        EXPECT_GT(pack.rounding, 0 * mm) << suit::name(t);
        EXPECT_LT(pack.rounding, pack.half_extents.forward) << suit::name(t);
    }
}

// A pack whose bottom face is narrower than its top, on otherwise suit proportions.
BodyProportions taperedProportions() {
    BodyProportions p = suitGeometry(suit::SuitType::k_medium).body_proportions;
    p.backpack_top_half_right = 200 * mm;
    p.backpack_bottom_half_right = 100 * mm;
    p.backpack_bottom_up = p.yoke_bottom_up - 400 * mm;
    return p;
}

TEST(BackpackHalfRightAtTest, IsTheBottomWidthAtAndBelowTheBottomFace) {
    BodyProportions const p = taperedProportions();
    BodyLandmarks const land = bodyLandmarks(p);
    EXPECT_EQ(backpackHalfRightAt(p, land.backpack_bottom), p.backpack_bottom_half_right);
    EXPECT_EQ(backpackHalfRightAt(p, land.backpack_bottom - 1 * mm), p.backpack_bottom_half_right);
    EXPECT_EQ(backpackHalfRightAt(p, 0 * mm), p.backpack_bottom_half_right);
}

TEST(BackpackHalfRightAtTest, IsTheTopWidthAtAndAboveTheTopFace) {
    BodyProportions const p = taperedProportions();
    BodyLandmarks const land = bodyLandmarks(p);
    EXPECT_EQ(backpackHalfRightAt(p, land.backpack_top), p.backpack_top_half_right);
    EXPECT_EQ(backpackHalfRightAt(p, land.backpack_top + 1 * mm), p.backpack_top_half_right);
    EXPECT_EQ(backpackHalfRightAt(p, land.backpack_top + 5000 * mm), p.backpack_top_half_right);
}

TEST(BackpackHalfRightAtTest, IsTheMeanAtTheMidHeight) {
    for (BodyProportions const& p :
         {taperedProportions(), suitGeometry(suit::SuitType::k_light).body_proportions,
          suitGeometry(suit::SuitType::k_heavy).body_proportions}) {
        BodyLandmarks const land = bodyLandmarks(p);
        MilliMeterI32 const mid = (land.backpack_bottom + land.backpack_top) / 2;
        MilliMeterI32 const mean = (p.backpack_bottom_half_right + p.backpack_top_half_right) / 2;
        MilliMeterI32 const at = backpackHalfRightAt(p, mid);
        EXPECT_LE(at, mean + 1 * mm);
        EXPECT_GE(at, mean - 1 * mm);
    }
}

TEST(BackpackHalfRightAtTest, IsMonotoneAndStaysBetweenBottomAndTopOverASweep) {
    for (BodyProportions const& p :
         {taperedProportions(), suitGeometry(suit::SuitType::k_light).body_proportions,
          suitGeometry(suit::SuitType::k_medium).body_proportions,
          suitGeometry(suit::SuitType::k_heavy).body_proportions}) {
        BodyLandmarks const land = bodyLandmarks(p);
        MilliMeterI32 previous = backpackHalfRightAt(p, land.backpack_bottom - 50 * mm);
        for (MilliMeterI32 up = land.backpack_bottom - 50 * mm; up <= land.backpack_top + 50 * mm;
             up += 1 * mm) {
            MilliMeterI32 const w = backpackHalfRightAt(p, up);
            EXPECT_GE(w, previous) << up.numerical_value_in(mm);
            EXPECT_GE(w, p.backpack_bottom_half_right);
            EXPECT_LE(w, p.backpack_top_half_right);
            previous = w;
        }
    }
}

TEST(BackpackHalfRightAtTest, IsConstantForAnUntaperedPack) {
    BodyProportions p = taperedProportions();
    p.backpack_bottom_half_right = p.backpack_top_half_right;
    BodyLandmarks const land = bodyLandmarks(p);
    for (MilliMeterI32 up = land.backpack_bottom - 20 * mm; up <= land.backpack_top + 20 * mm;
         up += 7 * mm) {
        EXPECT_EQ(backpackHalfRightAt(p, up), p.backpack_top_half_right);
    }
}

// --- bodyLandmarks, inflatedPart, buildEyeOrbs ---

TEST(BodyLandmarksTest, EveryFieldIsItsDocumentedExpression) {
    std::vector<BodyProportions> rows = {handMadeProportions()};
    for (suit::SuitType const t : k_suit_types) rows.push_back(suitGeometry(t).body_proportions);
    for (BodyProportions const& p : rows) {
        BodyLandmarks const l = bodyLandmarks(p);
        EXPECT_EQ(l.chest_center_up, (p.chest_joint_up + p.shoulder_up) / 2);
        EXPECT_EQ(l.hip_up, p.hip_up);
        EXPECT_EQ(l.chest_front, p.chest.half_forward + p.inflation);
        EXPECT_EQ(l.head_center, (FrameOffsetMm{.right = 0 * mm,
                                                .forward = p.helmet_forward,
                                                .up = p.inflation + p.stature - p.helmet_half.up}));
        EXPECT_EQ(
            l.head_reach,
            std::max({p.helmet_half.right, p.helmet_half.forward, p.helmet_half.up}) + p.inflation);
        EXPECT_EQ(l.head_front, p.helmet_forward + p.helmet_half.forward + p.inflation);
        EXPECT_EQ(l.waist_back,
                  -(std::max(p.abdomen.half_forward, p.pelvis.half_forward) + p.inflation / 2));
        EXPECT_EQ(l.backpack_bottom, p.backpack_bottom_up);
        EXPECT_EQ(l.backpack_top, p.yoke_bottom_up);
        EXPECT_EQ(l.backpack_center_up,
                  l.backpack_bottom + (l.backpack_top - l.backpack_bottom) / 2);
        EXPECT_EQ(l.backpack_forward, l.waist_back - p.backpack_half_forward);
        EXPECT_EQ(l.backpack_rear, l.backpack_forward - p.backpack_half_forward);
    }
}

TEST(BodyLandmarksTest, ThePackSitsBehindTheBodyItsRearFurthestBack) {
    for (suit::SuitType const t : k_suit_types) {
        BodyLandmarks const l = bodyLandmarks(suitGeometry(t).body_proportions);
        EXPECT_LT(l.backpack_rear, l.backpack_forward) << suit::name(t);
        EXPECT_LT(l.backpack_forward, 0 * mm) << suit::name(t);
    }
}

// One hand-made part of each shape, with every field the shape reads set to a distinct value.
std::array<BodyPart, 5> oneOfEachShape() {
    FrameOffsetMm const a{.right = 11 * mm, .forward = -7 * mm, .up = 900 * mm};
    FrameOffsetMm const b{.right = 31 * mm, .forward = 5 * mm, .up = 600 * mm};
    BodyPart const sphere =
        detail::bodySphere(BodyPartKind::k_knee_joint, BodySide::k_right, a, 45 * mm);
    BodyPart const ellipsoid =
        detail::bodyEllipsoid(BodyPartKind::k_hand, BodySide::k_left, a,
                              {.right = 30 * mm, .forward = 50 * mm, .up = 20 * mm});
    BodyPart const capsule = detail::bodyCapsule(BodyPartKind::k_thigh, BodySide::k_right, a, b,
                                                 {.start = 70 * mm, .end = 55 * mm});
    BodyPart const tapered = detail::bodyBox(
        BodyPartKind::k_chest, BodySide::k_center, a,
        {.right = 160 * mm, .forward = 110 * mm, .up = 150 * mm}, 120 * mm, 30 * mm);
    BodyPart const untapered =
        detail::bodyBox(BodyPartKind::k_foot, BodySide::k_left, a,
                        {.right = 50 * mm, .forward = 120 * mm, .up = 40 * mm}, 0 * mm, 15 * mm);
    return {sphere, ellipsoid, capsule, tapered, untapered};
}

TEST(InflatedPartTest, EachShapeGrowsExactlyItsDocumentedFields) {
    MilliMeterI32 const d = 17 * mm;
    for (BodyPart const& part : oneOfEachShape()) {
        BodyPart const grown_part = inflatedPart(part, d);
        BodyPart expected = part;
        switch (part.shape) {
            case BodyPartShape::k_sphere:
                expected.radius = part.radius + d;
                break;
            case BodyPartShape::k_ellipsoid:
                expected.half_extents = grown(part.half_extents, d);
                break;
            case BodyPartShape::k_capsule:
                expected.radius = part.radius + d;
                expected.end_radius = part.end_radius + d;
                break;
            case BodyPartShape::k_box:
                expected.half_extents = grown(part.half_extents, d);
                expected.rounding = part.rounding + d;
                if (part.taper_bottom_half_right > 0 * mm) {
                    expected.taper_bottom_half_right = part.taper_bottom_half_right + d;
                }
                break;
        }
        EXPECT_EQ(grown_part, expected) << static_cast<int>(part.shape);
        EXPECT_EQ(grown_part.a, part.a);
        EXPECT_EQ(grown_part.b, part.b);
        EXPECT_EQ(grown_part.kind, part.kind);
        EXPECT_EQ(grown_part.side, part.side);
        EXPECT_EQ(grown_part.shape, part.shape);
    }
}

TEST(InflatedPartTest, AZeroTaperStaysZero) {
    BodyPart const untapered = oneOfEachShape()[4];
    ASSERT_EQ(untapered.taper_bottom_half_right, 0 * mm);
    EXPECT_EQ(inflatedPart(untapered, 25 * mm).taper_bottom_half_right, 0 * mm);
}

TEST(InflatedPartTest, AZeroDeltaIsTheIdentity) {
    for (BodyPart const& part : oneOfEachShape()) {
        EXPECT_EQ(inflatedPart(part, 0 * mm), part) << static_cast<int>(part.shape);
    }
}

TEST(InflatedPartTest, TwoInflationsAddUp) {
    for (BodyPart const& part : oneOfEachShape()) {
        EXPECT_EQ(inflatedPart(inflatedPart(part, 7 * mm), 13 * mm), inflatedPart(part, 20 * mm))
            << static_cast<int>(part.shape);
    }
}

struct NamedProportions {
    std::string name;
    BodyProportions p;
};

std::vector<NamedProportions> everyProportions() {
    std::vector<NamedProportions> rows = {{"hand-made", handMadeProportions()}};
    for (suit::SuitType const t : k_suit_types) {
        rows.push_back({std::string(suit::name(t)), suitGeometry(t).body_proportions});
    }
    return rows;
}

TEST(BuildEyeOrbsTest, FollowsTheDocumentedFormula) {
    for (NamedProportions const& row : everyProportions()) {
        BodyProportions const& p = row.p;
        for (std::size_t const count : {std::size_t{6}, k_eye_orb_max}) {
            EyeOrbs const orbs = buildEyeOrbs(p, count, p.inflation);
            ASSERT_EQ(orbs.count, count) << row.name;
            long long const big_a = (p.helmet_half.right + p.inflation).numerical_value_in(mm);
            long long const big_b = (p.helmet_half.forward + p.inflation).numerical_value_in(mm);
            long long const w = big_a * k_eye_spread_percent / 100;
            for (std::size_t i = 0; i < count; ++i) {
                std::size_t const left = i < count / 2 ? i : count - 1 - i;
                long long const left_right = -(
                    w - (static_cast<long long>(left) * 2 * w / static_cast<long long>(count - 1)));
                long long const right = i < count / 2 ? left_right : -left_right;
                long long const forward =
                    big_b * detail::isqrtFloor((big_a * big_a) - (right * right)) / big_a;
                EXPECT_EQ(orbs.orbs[i].center.right.numerical_value_in(mm), right) << row.name << i;
                EXPECT_EQ(orbs.orbs[i].center.forward,
                          p.helmet_forward + static_cast<int>(forward) * mm - k_eye_orb_radius / 2)
                    << row.name << " " << i;
                EXPECT_EQ(orbs.orbs[i].center.up, p.eye_up) << row.name << " " << i;
                EXPECT_EQ(orbs.orbs[i].radius, k_eye_orb_radius) << row.name << " " << i;
            }
            for (std::size_t i = count; i < k_eye_orb_max; ++i) {
                EXPECT_EQ(orbs.orbs[i], EyeOrb{}) << row.name << " " << i;
            }
        }
    }
}

TEST(BuildEyeOrbsTest, MirroredOrbsRunLeftToRightAtEyeHeight) {
    for (NamedProportions const& row : everyProportions()) {
        EyeOrbs const eyes = buildEyeOrbs(row.p, k_eye_orb_max, row.p.inflation);
        std::span<EyeOrb const> const orbs(eyes.orbs.data(), eyes.count);
        for (std::size_t i = 1; i < orbs.size(); ++i) {
            EXPECT_LT(orbs[i - 1].center.right, orbs[i].center.right) << row.name << " " << i;
        }
        for (std::size_t i = 0; i < orbs.size() / 2; ++i) {
            EyeOrb const& left = orbs[i];
            EyeOrb const& right = orbs[orbs.size() - 1 - i];
            EXPECT_EQ(left.center, mirroredAcrossRight(right.center)) << row.name << " " << i;
            EXPECT_EQ(left.radius, right.radius) << row.name << " " << i;
        }
        for (EyeOrb const& orb : orbs) EXPECT_EQ(orb.center.up, row.p.eye_up) << row.name;
    }
}

TEST(BuildEyeOrbsTest, EveryCentreLiesInsideTheDrawnHeadsBoundingBox) {
    for (NamedProportions const& row : everyProportions()) {
        BodyPart const head = buildBody(row.p)[toUnderlying(BodyPartKind::k_head)];
        ASSERT_EQ(head.shape, BodyPartShape::k_ellipsoid) << row.name;
        EyeOrbs const eyes = buildEyeOrbs(row.p, k_eye_orb_max, row.p.inflation);
        for (std::size_t i = 0; i < eyes.count; ++i) {
            EyeOrb const& orb = eyes.orbs[i];
            FrameOffsetMm const rel{.right = orb.center.right - head.a.right,
                                    .forward = orb.center.forward - head.a.forward,
                                    .up = orb.center.up - head.a.up};
            EXPECT_LT(rel.right < 0 * mm ? -rel.right : rel.right, head.half_extents.right)
                << row.name;
            EXPECT_LT(rel.forward < 0 * mm ? -rel.forward : rel.forward, head.half_extents.forward)
                << row.name;
            EXPECT_LT(rel.up < 0 * mm ? -rel.up : rel.up, head.half_extents.up) << row.name;
        }
    }
}

TEST(SuitEyeOrbsTest, IsBuildEyeOrbsOfTheRowsProportionsOnTheDrawnHelmet) {
    for (suit::SuitType const t : k_suit_types) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        std::size_t const count = armorLayout(t).helmet_optics;
        EyeOrbs const built = buildEyeOrbs(p, count, p.inflation);
        std::span<EyeOrb const> const orbs = suitEyeOrbs(t);
        ASSERT_EQ(orbs.size(), count) << suit::name(t);
        for (std::size_t i = 0; i < count; ++i) {
            EXPECT_EQ(orbs[i], built.orbs[i]) << suit::name(t) << " " << i;
        }
    }
}

// The row's shape for every count class (2, the maximum, the suits' own) and
// both seat-inflation classes (0 and positive).
std::vector<std::size_t> eyeCountClasses() {
    std::vector<std::size_t> counts = {2, k_eye_orb_max};
    for (suit::SuitType const t : k_suit_types) counts.push_back(armorLayout(t).helmet_optics);
    return counts;
}

TEST(BuildEyeOrbsTest, EveryCountAndSeatGivesAMirroredRowAtEyeHeightThenEmptyEntries) {
    for (NamedProportions const& row : everyProportions()) {
        for (std::size_t const count : eyeCountClasses()) {
            for (MilliMeterI32 const seat : {0 * mm, row.p.inflation}) {
                SCOPED_TRACE(row.name + " count " + std::to_string(count) + " seat " +
                             std::to_string(seat.numerical_value_in(mm)));
                EyeOrbs const eyes = buildEyeOrbs(row.p, count, seat);
                ASSERT_EQ(eyes.count, count);
                for (std::size_t i = 0; i < count; ++i) {
                    EXPECT_EQ(eyes.orbs[i].center.up, row.p.eye_up) << i;
                    EXPECT_EQ(eyes.orbs[i].radius, k_eye_orb_radius) << i;
                    if (i > 0) {
                        EXPECT_LT(eyes.orbs[i - 1].center.right, eyes.orbs[i].center.right) << i;
                    }
                    EXPECT_EQ(eyes.orbs[i].center,
                              mirroredAcrossRight(eyes.orbs[count - 1 - i].center))
                        << i;
                }
                for (std::size_t i = count; i < k_eye_orb_max; ++i) {
                    EXPECT_EQ(eyes.orbs[i], EyeOrb{}) << i;
                }
            }
        }
    }
}

double eyeMm(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

bool strictlyIncreasing(EyeOrbs const& eyes) {
    for (std::size_t i = 1; i < eyes.count; ++i) {
        if (eyes.orbs[i - 1].center.right >= eyes.orbs[i].center.right) return false;
    }
    return true;
}

TEST(BuildEyeOrbsTest, RightIsStrictlyIncreasingExactlyWhenTwiceTheSpreadCoversTheGaps) {
    for (std::size_t const count : eyeCountClasses()) {
        for (int half_right = 1; half_right <= 20; ++half_right) {
            BodyProportions p = handMadeProportions();
            p.helmet_half.right = half_right * mm;
            I64 const w = static_cast<I64>(half_right) * k_eye_spread_percent / 100;
            bool const covers = 2 * w >= static_cast<I64>(count) - 1;
            EXPECT_EQ(strictlyIncreasing(buildEyeOrbs(p, count, 0 * mm)), covers)
                << "count " << count << " half right " << half_right;
        }
    }
}

TEST(BuildEyeOrbsTest, ALargerSeatInflationMovesEveryOpticOutward) {
    for (NamedProportions const& row : everyProportions()) {
        for (std::size_t const count : eyeCountClasses()) {
            SCOPED_TRACE(row.name + " count " + std::to_string(count));
            EyeOrbs const inner = buildEyeOrbs(row.p, count, 0 * mm);
            EyeOrbs const outer = buildEyeOrbs(row.p, count, row.p.inflation + 10 * mm);
            for (std::size_t i = 0; i < count; ++i) {
                EXPECT_GE(std::abs(eyeMm(outer.orbs[i].center.right)),
                          std::abs(eyeMm(inner.orbs[i].center.right)))
                    << i;
                EXPECT_GT(outer.orbs[i].center.forward, inner.orbs[i].center.forward) << i;
            }
        }
    }
}

// Neighbouring centres at least two radii apart (body frame, mm).
void expectSpaced(std::span<EyeOrb const> orbs) {
    double const gap = 2.0 * eyeMm(k_eye_orb_radius);
    for (std::size_t i = 1; i < orbs.size(); ++i) {
        double const dr = eyeMm(orbs[i].center.right - orbs[i - 1].center.right);
        double const df = eyeMm(orbs[i].center.forward - orbs[i - 1].center.forward);
        double const du = eyeMm(orbs[i].center.up - orbs[i - 1].center.up);
        EXPECT_GE(std::sqrt((dr * dr) + (df * df) + (du * du)), gap) << i;
    }
}

TEST(SuitEyeOrbsTest, TheMidEyesAreTheSuitsOpticCountSeatedOnTheDrawnHeadAndSpaced) {
    double const r = eyeMm(k_eye_orb_radius);
    for (suit::SuitType const t : k_suit_types) {
        SCOPED_TRACE(suit::name(t));
        std::span<EyeOrb const> const orbs = suitEyeOrbs(t);
        ASSERT_EQ(orbs.size(), armorLayout(t).helmet_optics);
        BodyPart const head = suitBody(t)[toUnderlying(BodyPartKind::k_head)];
        ASSERT_EQ(head.kind, BodyPartKind::k_head);
        for (std::size_t i = 0; i < orbs.size(); ++i) {
            double const v =
                bodyPartOutsideMm(head, eyeMm(orbs[i].center.right), eyeMm(orbs[i].center.forward),
                                  eyeMm(orbs[i].center.up));
            EXPECT_GE(v, -r) << i;
            EXPECT_LE(v, r / 2.0) << i;
        }
        expectSpaced(orbs);
    }
}

TEST(SuitHelmetOpticsTest, MatchesTheMidEyesInCountUpAndSideAndIsSpaced) {
    for (suit::SuitType const t : k_suit_types) {
        SCOPED_TRACE(suit::name(t));
        std::span<EyeOrb const> const mesh = suitHelmetOptics(t);
        std::span<EyeOrb const> const mid = suitEyeOrbs(t);
        ASSERT_EQ(mesh.size(), armorLayout(t).helmet_optics);
        ASSERT_EQ(mesh.size(), mid.size());
        for (std::size_t i = 0; i < mesh.size(); ++i) {
            EXPECT_EQ(mesh[i].center.up, mid[i].center.up) << i;
            EXPECT_EQ(mesh[i].center.right > 0 * mm, mid[i].center.right > 0 * mm) << i;
            EXPECT_EQ(mesh[i].center.right < 0 * mm, mid[i].center.right < 0 * mm) << i;
            EXPECT_EQ(mesh[i].radius, k_eye_orb_radius) << i;
        }
        expectSpaced(mesh);
    }
}

TEST(BodyTest, TheHandCentreIsTheWristPlusThePalmOffsetForward) {
    for (NamedBody const& body : allBodies()) {
        for (Bone const wrist_bone : {Bone::k_left_hand, Bone::k_right_hand}) {
            BodyPart const& hand = wrist_bone == Bone::k_right_hand
                                       ? rightPart(body, BodyPartKind::k_hand)
                                       : leftPart(body, BodyPartKind::k_hand);
            FrameOffsetMm const wrist = jointOf(body, wrist_bone);
            EXPECT_EQ(hand.a.right, wrist.right) << body.name;
            EXPECT_EQ(hand.a.up, wrist.up) << body.name;
            EXPECT_EQ(hand.a.forward, wrist.forward + buildHand(body.proportions).wrist_to_palm)
                << body.name;
        }
    }
}

TEST(BodyTest, EveryJointSphereSitsOnItsBonesJoint) {
    for (NamedBody const& body : allBodies()) {
        Skeleton const skeleton = buildSkeleton(body.proportions);
        for (BodyPart const& part : body.parts) {
            BodyPartBones const bones = bodyPartBones(part.kind, part.side);
            if (part.shape == BodyPartShape::k_capsule) {
                EXPECT_EQ(part.a, skeleton.joint[toUnderlying(bones.bone)]) << body.name;
                EXPECT_EQ(part.b, skeleton.joint[toUnderlying(bones.end_bone)]) << body.name;
            }
            if (part.shape == BodyPartShape::k_sphere) {
                EXPECT_EQ(part.a, skeleton.joint[toUnderlying(bones.bone)])
                    << body.name << " kind " << static_cast<int>(part.kind);
            }
        }
    }
}

// The core elbow ball is the widest capsule end on the elbow plus 6 mm.
TEST(BodyTest, TheElbowBallIsTheWidestCapsuleEndPlus6Mm) {
    for (suit::SuitType const t : k_suit_types) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_EQ(p.elbow_joint_radius,
                  std::max(p.upper_arm_radius.end, p.forearm_radius.start) + 6 * mm)
            << suit::name(t);
    }
}

/// \brief `bodySilhouette`'s documented expression, written out field by field.
BodySilhouette expectedSilhouette(BodyProportions const& p) {
    MilliMeterI32 const h = p.inflation / 2;
    return {.shoulder = p.shoulder_half_width +
                        std::max(p.shoulder_joint_radius, p.upper_arm_radius.start) + h,
            .chest = p.chest.top_half_right + h,
            .waist = p.abdomen.bottom_half_right + h,
            .hip = p.hip_half_width + std::max(p.hip_joint_radius, p.thigh_radius.start) + h};
}

TEST(BodySilhouetteTest, EachSuitsSilhouetteIsTheDocumentedExpression) {
    for (suit::SuitType const t : k_suit_types) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        EXPECT_EQ(bodySilhouette(p), expectedSilhouette(p)) << suit::name(t);
    }
}

TEST(BodySilhouetteTest, TheShoulderTakesTheLargerOfTheJointAndTheUpperArmRadius) {
    BodyProportions joint_wider = handMadeProportions();
    joint_wider.shoulder_joint_radius = joint_wider.upper_arm_radius.start + 7 * mm;
    BodyProportions arm_wider = handMadeProportions();
    arm_wider.shoulder_joint_radius = arm_wider.upper_arm_radius.start - 7 * mm;
    EXPECT_EQ(bodySilhouette(joint_wider).shoulder, joint_wider.shoulder_half_width +
                                                        joint_wider.shoulder_joint_radius +
                                                        joint_wider.inflation / 2);
    EXPECT_EQ(
        bodySilhouette(arm_wider).shoulder,
        arm_wider.shoulder_half_width + arm_wider.upper_arm_radius.start + arm_wider.inflation / 2);
}

TEST(BodySilhouetteTest, TheHipTakesTheLargerOfTheJointAndTheThighRadius) {
    BodyProportions joint_wider = handMadeProportions();
    joint_wider.hip_joint_radius = joint_wider.thigh_radius.start + 7 * mm;
    BodyProportions thigh_wider = handMadeProportions();
    thigh_wider.hip_joint_radius = thigh_wider.thigh_radius.start - 7 * mm;
    EXPECT_EQ(
        bodySilhouette(joint_wider).hip,
        joint_wider.hip_half_width + joint_wider.hip_joint_radius + joint_wider.inflation / 2);
    EXPECT_EQ(
        bodySilhouette(thigh_wider).hip,
        thigh_wider.hip_half_width + thigh_wider.thigh_radius.start + thigh_wider.inflation / 2);
}

TEST(BodySilhouetteTest, AnOddInflationAddsItsTruncatedHalf) {
    BodyProportions odd = handMadeProportions();
    odd.inflation = (2 * (odd.inflation / 2)) + (1 * mm);
    BodyProportions even = odd;
    even.inflation -= 1 * mm;
    EXPECT_EQ(bodySilhouette(odd), bodySilhouette(even));
    EXPECT_EQ(bodySilhouette(odd), expectedSilhouette(odd));
}

TEST(BodySilhouetteTest, AZeroInflationIsTheCoreSilhouette) {
    BodyProportions p = handMadeProportions();
    p.inflation = 0 * mm;
    BodySilhouette const s = bodySilhouette(p);
    EXPECT_EQ(s.chest, p.chest.top_half_right);
    EXPECT_EQ(s.waist, p.abdomen.bottom_half_right);
    EXPECT_EQ(s.shoulder,
              p.shoulder_half_width + std::max(p.shoulder_joint_radius, p.upper_arm_radius.start));
    EXPECT_EQ(s.hip, p.hip_half_width + std::max(p.hip_joint_radius, p.thigh_radius.start));
}

TEST(BodySilhouetteTest, FieldsTheFormulaDoesNotReadLeaveItUnchanged) {
    BodyProportions const p = handMadeProportions();
    BodyProportions q = p;
    q.stature += 50 * mm;
    q.chest_joint_up += 20 * mm;
    q.chest.half_forward += 15 * mm;
    q.chest.bottom_half_right -= 5 * mm;
    q.abdomen.top_half_right -= 3 * mm;
    q.pelvis.top_half_right -= 4 * mm;
    q.neck_radius += 6 * mm;
    q.forearm_radius.start += 2 * mm;
    q.thigh_radius.end += 3 * mm;
    EXPECT_EQ(bodySilhouette(q), bodySilhouette(p));
}

// A5: at each torso seam every sampled point of the lower block's cross-section lies inside the
// upper or the lower block, on both layers of every suit.
TEST(SuitBodyTest, NoGrooveOpensAtEitherTorsoSeam) {
    struct Seam {
        BodyPartKind upper;
        BodyPartKind lower;
        MilliMeterI32 up;
    };
    for (suit::SuitType const t : k_suit_types) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        for (bool const drawn : {false, true}) {
            std::span<BodyPart const> const body = drawn ? suitBody(t) : suitCoreBody(t);
            for (Seam const& seam : {Seam{.upper = BodyPartKind::k_chest,
                                          .lower = BodyPartKind::k_abdomen,
                                          .up = p.chest_joint_up},
                                     Seam{.upper = BodyPartKind::k_abdomen,
                                          .lower = BodyPartKind::k_pelvis,
                                          .up = p.abdomen_joint_up}}) {
                BodyPart const& upper = body[toUnderlying(seam.upper)];
                BodyPart const& lower = body[toUnderlying(seam.lower)];
                double const top = lower.half_extents.right.numerical_value_in(mm);
                double const bottom = lower.taper_bottom_half_right > 0 * mm
                                          ? lower.taper_bottom_half_right.numerical_value_in(mm)
                                          : top;
                double const lo = (lower.a.up - lower.half_extents.up).numerical_value_in(mm);
                double const hi = (lower.a.up + lower.half_extents.up).numerical_value_in(mm);
                double const z = seam.up.numerical_value_in(mm);
                double const w = std::floor(bottom + ((top - bottom) * (z - lo) / (hi - lo)));
                double const top_d = lower.half_extents.forward.numerical_value_in(mm);
                double const bottom_d = lower.taper_bottom_half_forward > 0 * mm
                                            ? lower.taper_bottom_half_forward.numerical_value_in(mm)
                                            : top_d;
                double const d = std::floor(bottom_d + ((top_d - bottom_d) * (z - lo) / (hi - lo)));
                std::vector<std::pair<double, double>> samples;
                for (double const x : {0.0, std::floor(w / 2), w - 1}) samples.emplace_back(x, 0.0);
                for (double const y : {0.0, std::floor(d / 2), d - 1}) samples.emplace_back(0.0, y);
                for (auto const& [x, y] : samples) {
                    double const outside = std::min(bodyPartOutsideMm(upper, x, y, z),
                                                    bodyPartOutsideMm(lower, x, y, z));
                    EXPECT_LE(outside, 0.0)
                        << suit::name(t) << (drawn ? " drawn " : " core ")
                        << static_cast<int>(seam.lower) << " x=" << x << " y=" << y;
                }
            }
        }
    }
}

// --- torsoHalfForwardAt ---

// A hand-made row for the side-profile line: `u0 = 820`, `u1 = 1370` (span 550), `f0` and `f1` as
// given.
BodyProportions profileRow(int f0, int f1) {
    BodyProportions p = suitGeometry(suit::SuitType::k_light).body_proportions;
    p.crotch_up = 800 * mm;
    p.pelvis.rounding = 20 * mm;
    p.shoulder_up = 1400 * mm;
    p.chest.rounding = 30 * mm;
    p.pelvis.bottom_half_forward = f0 * mm;
    p.chest.half_forward = f1 * mm;
    return p;
}

// The documented formula, integer arithmetic with `/` truncating toward zero.
MilliMeterI32 profileFormula(BodyProportions const& p, MilliMeterI32 up) {
    int const u0 = (p.crotch_up + p.pelvis.rounding).numerical_value_in(mm);
    int const u1 = (p.shoulder_up - p.chest.rounding).numerical_value_in(mm);
    int const f0 = p.pelvis.bottom_half_forward.numerical_value_in(mm);
    int const f1 = p.chest.half_forward.numerical_value_in(mm);
    int const u = std::clamp(up.numerical_value_in(mm), u0, u1);
    return (f0 + ((f1 - f0) * (u - u0) / (u1 - u0))) * mm;
}

TEST(TorsoHalfForwardAtTest, IsTheFormulaBelowAtBetweenAtAndAboveTheLinesEnds) {
    for (BodyProportions const& p :
         {profileRow(60, 120), profileRow(90, 90), profileRow(120, 60)}) {
        for (int const up : {0, 700, 819, 820, 821, 1000, 1100, 1369, 1370, 1371, 2000}) {
            EXPECT_EQ(torsoHalfForwardAt(p, up * mm), profileFormula(p, up * mm)) << up;
        }
        EXPECT_EQ(torsoHalfForwardAt(p, 820 * mm), p.pelvis.bottom_half_forward);
        EXPECT_EQ(torsoHalfForwardAt(p, 500 * mm), p.pelvis.bottom_half_forward);
        EXPECT_EQ(torsoHalfForwardAt(p, 1370 * mm), p.chest.half_forward);
        EXPECT_EQ(torsoHalfForwardAt(p, 1800 * mm), p.chest.half_forward);
    }
}

TEST(TorsoHalfForwardAtTest, TruncatesTowardZeroRisingAndFalling) {
    // 180 mm above u0 the line has risen 60 * 180 / 550 = 19.6 mm: 19 kept either way.
    EXPECT_EQ(torsoHalfForwardAt(profileRow(60, 120), 1000 * mm), 79 * mm);
    EXPECT_EQ(torsoHalfForwardAt(profileRow(120, 60), 1000 * mm), 101 * mm);
}

TEST(TorsoHalfForwardAtTest, StaysWithinItsEndsAndRisesWhenTheTopIsDeeper) {
    for (BodyProportions const& p :
         {profileRow(60, 120), profileRow(90, 90), profileRow(120, 60)}) {
        MilliMeterI32 const lo = std::min(p.pelvis.bottom_half_forward, p.chest.half_forward);
        MilliMeterI32 const hi = std::max(p.pelvis.bottom_half_forward, p.chest.half_forward);
        MilliMeterI32 previous = torsoHalfForwardAt(p, 700 * mm);
        for (int up = 700; up <= 1500; ++up) {
            MilliMeterI32 const f = torsoHalfForwardAt(p, up * mm);
            EXPECT_GE(f, lo) << up;
            EXPECT_LE(f, hi) << up;
            if (p.chest.half_forward >= p.pelvis.bottom_half_forward) EXPECT_GE(f, previous) << up;
            previous = f;
        }
    }
}

TEST(TorsoHalfForwardAtTest, FieldsTheFormulaDoesNotReadLeaveItUnchanged) {
    BodyProportions const p = profileRow(60, 120);
    BodyProportions q = p;
    q.stature += 50 * mm;
    q.abdomen.half_forward += 7 * mm;
    q.abdomen.bottom_half_forward += 3 * mm;
    q.abdomen.rounding += 2 * mm;
    q.abdomen.top_half_right += 9 * mm;
    q.chest.bottom_half_forward += 4 * mm;
    q.pelvis.half_forward += 5 * mm;
    for (int up = 700; up <= 1500; up += 7) {
        EXPECT_EQ(torsoHalfForwardAt(q, up * mm), torsoHalfForwardAt(p, up * mm)) << up;
    }
}

// --- the forward taper through inflatedPart and buildCoreBody ---

TEST(InflatedPartTest, APositiveForwardTaperGrowsAndAZeroOneStaysZero) {
    BodyPart tapered = oneOfEachShape()[3];
    tapered.taper_bottom_half_forward = 80 * mm;
    EXPECT_EQ(inflatedPart(tapered, 12 * mm).taper_bottom_half_forward, 92 * mm);
    BodyPart const untapered = oneOfEachShape()[4];
    ASSERT_EQ(untapered.taper_bottom_half_forward, 0 * mm);
    EXPECT_EQ(inflatedPart(untapered, 12 * mm).taper_bottom_half_forward, 0 * mm);
}

TEST(BodyTest, EachTorsoBlockCarriesItsBottomHalfDepthAsItsForwardTaper) {
    for (NamedBody const& body : allBodies()) {
        BodyProportions const& p = body.proportions;
        MilliMeterI32 const grow = body.drawn ? p.inflation / 2 : 0 * mm;
        for (auto const& [kind, block] : {std::pair{BodyPartKind::k_chest, p.chest},
                                          std::pair{BodyPartKind::k_abdomen, p.abdomen},
                                          std::pair{BodyPartKind::k_pelvis, p.pelvis}}) {
            MilliMeterI32 const expected =
                block.bottom_half_forward > 0 * mm ? block.bottom_half_forward + grow : 0 * mm;
            EXPECT_EQ(center(body, kind).taper_bottom_half_forward, expected)
                << body.name << " " << static_cast<int>(kind);
        }
        for (BodyPart const& part : body.parts) {
            if (part.kind == BodyPartKind::k_chest || part.kind == BodyPartKind::k_abdomen ||
                part.kind == BodyPartKind::k_pelvis) {
                continue;
            }
            EXPECT_EQ(part.taper_bottom_half_forward, 0 * mm)
                << body.name << " " << static_cast<int>(part.kind);
        }
    }
}

TEST(SuitBodyTest, EveryShippedTorsoBlockIsTaperedInDepth) {
    for (suit::SuitType const t : k_suit_types) {
        for (BodyPartKind const kind :
             {BodyPartKind::k_chest, BodyPartKind::k_abdomen, BodyPartKind::k_pelvis}) {
            EXPECT_GT(suitCoreBody(t)[toUnderlying(kind)].taper_bottom_half_forward, 0 * mm)
                << suit::name(t) << " " << static_cast<int>(kind);
        }
    }
}

// --- A5: the side profile; A6: the hidden hip ball ---

// The smallest value of the three torso blocks of `body` at `(0, forward, up)`.
double torsoOutsideMm(std::span<BodyPart const> body, double forward, double up) {
    double best = std::numeric_limits<double>::infinity();
    for (BodyPartKind const kind :
         {BodyPartKind::k_chest, BodyPartKind::k_abdomen, BodyPartKind::k_pelvis}) {
        best = std::min(best, bodyPartOutsideMm(body[toUnderlying(kind)], 0.0, forward, up));
    }
    return best;
}

TEST(SuitBodyTest, TheTorsoFrontAndBackFollowTheSideProfileLineWithin1Point5Mm) {
    for (suit::SuitType const t : k_suit_types) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        int const u0 = (p.crotch_up + p.pelvis.rounding).numerical_value_in(mm);
        int const u1 = (p.shoulder_up - p.chest.rounding).numerical_value_in(mm);
        ASSERT_LT(u0, u1);
        for (bool const drawn : {false, true}) {
            std::span<BodyPart const> const body = drawn ? suitBody(t) : suitCoreBody(t);
            double const grow = drawn ? (p.inflation / 2).numerical_value_in(mm) : 0.0;
            int failures = 0;
            for (int u = u0; u <= u1; ++u) {
                double const f = torsoHalfForwardAt(p, u * mm).numerical_value_in(mm) + grow;
                for (double const sign : {1.0, -1.0}) {
                    double const in = torsoOutsideMm(body, sign * (f - 1.5), u);
                    double const out = torsoOutsideMm(body, sign * (f + 1.5), u);
                    if (in < 0.0 && out > 0.0) continue;
                    if (++failures <= 5) {
                        ADD_FAILURE() << suit::name(t) << (drawn ? " drawn" : " core") << " up "
                                      << u << (sign > 0 ? " front" : " back") << ": line " << f
                                      << " mm, inner probe " << in << ", outer probe " << out;
                    }
                }
            }
            EXPECT_EQ(failures, 0) << suit::name(t) << (drawn ? " drawn" : " core");
        }
    }
}

// The 26 unit directions toward the faces, edges and corners of a cube.
std::vector<std::array<double, 3>> cubeDirections() {
    std::vector<std::array<double, 3>> out;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            for (int z = -1; z <= 1; ++z) {
                if (x == 0 && y == 0 && z == 0) continue;
                double const n = std::sqrt(static_cast<double>((x * x) + (y * y) + (z * z)));
                out.push_back({x / n, y / n, z / n});
            }
        }
    }
    return out;
}

TEST(SuitBodyTest, TheHipBallLiesInsideTheThighOnBothSidesAndLayers) {
    std::vector<std::array<double, 3>> const directions = cubeDirections();
    ASSERT_EQ(directions.size(), 26U);
    for (NamedBody const& body : allBodies()) {
        if (body.name.starts_with("hand-made")) continue;
        for (bool const left : {false, true}) {
            BodyPart const& ball = left ? leftPart(body, BodyPartKind::k_hip_joint)
                                        : rightPart(body, BodyPartKind::k_hip_joint);
            BodyPart const& thigh = left ? leftPart(body, BodyPartKind::k_thigh)
                                         : rightPart(body, BodyPartKind::k_thigh);
            double const r = ball.radius.numerical_value_in(mm);
            for (std::array<double, 3> const& d : directions) {
                EXPECT_LT(bodyPartOutsideMm(thigh, ball.a.right.numerical_value_in(mm) + (r * d[0]),
                                            ball.a.forward.numerical_value_in(mm) + (r * d[1]),
                                            ball.a.up.numerical_value_in(mm) + (r * d[2])),
                          0.0)
                    << body.name << (left ? " left" : " right") << " " << d[0] << ", " << d[1]
                    << ", " << d[2];
            }
        }
    }
}

}  // namespace
}  // namespace unbound
