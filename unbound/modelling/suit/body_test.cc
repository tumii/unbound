#include "unbound/modelling/suit/body.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suit_types = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

FrameOffsetMm grown(FrameOffsetMm o, MilliMeterI32 by) {
    return {.right = o.right + by, .forward = o.forward + by, .up = o.up + by};
}

// A hand-made row: the light suit's proportions with every length 10 mm longer. Running the same
// relations over it shows buildBody's rules are formulas, not a lookup of the suit table.
BodyProportions handMadeProportions() {
    BodyProportions p = suitGeometry(suit::SuitType::k_light).body_proportions;
    MilliMeterI32 const d = 10 * mm;
    p.head_radius += d;
    p.neck_radius += d;
    p.shoulder_up += d;
    p.shoulder_half_width += d;
    p.shoulder_joint_radius += d;
    p.upper_arm_length += d;
    p.forearm_length += d;
    p.arm_radius += d;
    p.chest_half = grown(p.chest_half, d);
    p.abdomen_half = grown(p.abdomen_half, d);
    p.hip_half_width += d;
    p.hip_joint_radius += d;
    p.knee_up += d;
    p.ankle_up += d;
    p.leg_radius += d;
    p.foot_half = grown(p.foot_half, d);
    p.foot_forward += d;
    p.backpack_half = grown(p.backpack_half, d);
    return p;
}

MilliMeterI32 handMadeEyeHeight() {
    return suitGeometry(suit::SuitType::k_light).eye_height + 10 * mm;
}

struct NamedBody {
    std::string name;
    std::array<BodyPart, k_body_part_max> parts;
    MilliMeterI32 eye_height;
};

// Every body the relations below run over: the three suits' suitBody and the hand-made buildBody.
std::vector<NamedBody> allBodies() {
    std::vector<NamedBody> bodies;
    for (suit::SuitType const t : k_suit_types) {
        std::span<BodyPart const> const body = suitBody(t);
        NamedBody named{.name = std::string(suit::name(t)),
                        .parts = {},
                        .eye_height = suitGeometry(t).eye_height};
        for (std::size_t i = 0; i < body.size() && i < k_body_part_max; ++i)
            named.parts[i] = body[i];
        bodies.push_back(named);
    }
    bodies.push_back({.name = "hand-made",
                      .parts = buildBody(handMadeProportions(), handMadeEyeHeight()),
                      .eye_height = handMadeEyeHeight()});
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

TEST(BodyTest, PartCountsAddUp) {
    EXPECT_EQ(k_body_center_part_count + 2 * k_body_side_part_count, k_body_part_max);
    for (suit::SuitType const t : k_suit_types) {
        EXPECT_EQ(suitBody(t).size(), k_body_part_max) << suit::name(t);
    }
}

TEST(BodyTest, KindsAndSidesFollowTheDocumentedOrder) {
    std::array<BodyPartKind, k_body_center_part_count> const center_kinds = {
        BodyPartKind::k_head,  BodyPartKind::k_visor,   BodyPartKind::k_neck,
        BodyPartKind::k_chest, BodyPartKind::k_abdomen, BodyPartKind::k_backpack};
    std::array<BodyPartKind, k_body_side_part_count> const side_kinds = {
        BodyPartKind::k_shoulder_joint, BodyPartKind::k_upper_arm,
        BodyPartKind::k_elbow_joint,    BodyPartKind::k_forearm,
        BodyPartKind::k_wrist_joint,    BodyPartKind::k_hip_joint,
        BodyPartKind::k_thigh,          BodyPartKind::k_knee_joint,
        BodyPartKind::k_shin,           BodyPartKind::k_foot};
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
            EXPECT_EQ(left.half_extents, right.half_extents) << body.name << " " << i;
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

TEST(BodyTest, FootBoxBottomsRestOnTheFeetPlane) {
    for (NamedBody const& body : allBodies()) {
        for (BodyPart const* foot :
             {&leftPart(body, BodyPartKind::k_foot), &rightPart(body, BodyPartKind::k_foot)}) {
            EXPECT_EQ(foot->shape, BodyPartShape::k_box) << body.name;
            EXPECT_EQ(foot->a.up - foot->half_extents.up, 0 * mm) << body.name;
        }
    }
}

TEST(BodyTest, HeadIsCentredOnTheEye) {
    for (NamedBody const& body : allBodies()) {
        BodyPart const& head = center(body, BodyPartKind::k_head);
        EXPECT_EQ(head.shape, BodyPartShape::k_sphere) << body.name;
        EXPECT_EQ(head.a.up, body.eye_height) << body.name;
        EXPECT_EQ(head.a.right, 0 * mm) << body.name;
    }
}

TEST(SuitBodyTest, HeadTopStaysWithinTheSuitHeight) {
    for (suit::SuitType const t : k_suit_types) {
        BodyPart const& head = suitBody(t)[toUnderlying(BodyPartKind::k_head)];
        EXPECT_LE(head.a.up + head.radius, suit::describe(t).height) << suit::name(t);
    }
}

TEST(BodyTest, EveryPartUsesOnlyItsShapesFields) {
    FrameOffsetMm const zero{};
    for (NamedBody const& body : allBodies()) {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            BodyPart const& part = body.parts[i];
            if (part.shape == BodyPartShape::k_box) {
                EXPECT_EQ(part.radius, 0 * mm) << body.name << " " << i;
                EXPECT_GT(part.half_extents.right, 0 * mm) << body.name << " " << i;
                EXPECT_GT(part.half_extents.forward, 0 * mm) << body.name << " " << i;
                EXPECT_GT(part.half_extents.up, 0 * mm) << body.name << " " << i;
            } else {
                EXPECT_EQ(part.half_extents, zero) << body.name << " " << i;
                EXPECT_GT(part.radius, 0 * mm) << body.name << " " << i;
            }
            if (part.shape == BodyPartShape::k_capsule || part.shape == BodyPartShape::k_cylinder) {
                EXPECT_NE(part.a, part.b) << body.name << " " << i;
            }
        }
    }
}

TEST(BodyTest, ArmsHoldTheReadyPose) {
    for (NamedBody const& body : allBodies()) {
        BodyPart const& shoulder = rightPart(body, BodyPartKind::k_shoulder_joint);
        BodyPart const& elbow = rightPart(body, BodyPartKind::k_elbow_joint);
        BodyPart const& hand = rightPart(body, BodyPartKind::k_wrist_joint);
        EXPECT_LT(elbow.a.up, shoulder.a.up) << body.name;
        EXPECT_GT(hand.a.forward, elbow.a.forward) << body.name;
        EXPECT_EQ(hand.a.up, elbow.a.up) << body.name;
        BodyPart const& upper = rightPart(body, BodyPartKind::k_upper_arm);
        BodyPart const& forearm = rightPart(body, BodyPartKind::k_forearm);
        EXPECT_EQ(upper.a, shoulder.a) << body.name;
        EXPECT_EQ(upper.b, elbow.a) << body.name;
        EXPECT_EQ(forearm.a, elbow.a) << body.name;
        EXPECT_EQ(forearm.b, hand.a) << body.name;
    }
}

TEST(BodyTest, NeckRunsFromTheChestTopIntoTheHead) {
    for (NamedBody const& body : allBodies()) {
        BodyPart const& neck = center(body, BodyPartKind::k_neck);
        BodyPart const& chest = center(body, BodyPartKind::k_chest);
        BodyPart const& head = center(body, BodyPartKind::k_head);
        EXPECT_EQ(neck.a.up, chest.a.up + chest.half_extents.up) << body.name;
        MilliMeterI32 const dr = neck.b.right - head.a.right;
        MilliMeterI32 const df = neck.b.forward - head.a.forward;
        MilliMeterI32 const du = neck.b.up - head.a.up;
        EXPECT_LT(dr * dr + df * df + du * du, head.radius * head.radius) << body.name;
    }
}

TEST(BodyTest, LegSegmentsStartAtTheirJoints) {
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
    }
}

TEST(BodyTest, LandmarksMatchTheBuiltTorso) {
    BodyProportions const p = handMadeProportions();
    BodyLandmarks const land = bodyLandmarks(p);
    std::array<BodyPart, k_body_part_max> const body = buildBody(p, handMadeEyeHeight());
    BodyPart const& chest = body[toUnderlying(BodyPartKind::k_chest)];
    BodyPart const& abdomen = body[toUnderlying(BodyPartKind::k_abdomen)];
    BodyPart const& backpack = body[toUnderlying(BodyPartKind::k_backpack)];
    EXPECT_EQ(chest.a.up + chest.half_extents.up, land.chest_top);
    EXPECT_EQ(chest.a.up, land.chest_center_up);
    EXPECT_EQ(abdomen.a.up, land.abdomen_center_up);
    EXPECT_EQ(abdomen.a.up + abdomen.half_extents.up, chest.a.up - chest.half_extents.up);
    EXPECT_EQ(abdomen.a.up - abdomen.half_extents.up, land.hip_up);
    EXPECT_EQ(backpack.a.forward, land.backpack_forward);
    EXPECT_EQ(backpack.a.up - backpack.half_extents.up, land.backpack_bottom);
    EXPECT_EQ(backpack.a.up + backpack.half_extents.up, land.backpack_top);
}

TEST(BodyTest, BuildBodyFollowsItsProportions) {
    EXPECT_NE(buildBody(handMadeProportions(), handMadeEyeHeight()),
              suitGeometry(suit::SuitType::k_light).body);
}

TEST(SuitBodyTest, IsTheBodyBuiltFromTheRowsProportions) {
    for (suit::SuitType const t : k_suit_types) {
        SuitGeometry const& row = suitGeometry(t);
        std::array<BodyPart, k_body_part_max> const built =
            buildBody(row.body_proportions, row.eye_height);
        std::span<BodyPart const> const body = suitBody(t);
        ASSERT_EQ(body.size(), built.size());
        for (std::size_t i = 0; i < built.size(); ++i) EXPECT_EQ(body[i], built[i]) << i;
    }
}

TEST(SuitBodyTest, EveryPartExceptForearmsAndWristJointsStaysWithinTheCapsuleRadius) {
    auto const magnitude = [](MilliMeterI32 v) { return v < 0 * mm ? -v : v; };
    for (suit::SuitType const t : k_suit_types) {
        MilliMeterI32 const radius = suit::describe(t).radius;
        for (BodyPart const& part : suitBody(t)) {
            if (part.kind == BodyPartKind::k_forearm || part.kind == BodyPartKind::k_wrist_joint)
                continue;
            bool const box = part.shape == BodyPartShape::k_box;
            MilliMeterI32 const er = box ? part.half_extents.right : part.radius;
            MilliMeterI32 const ef = box ? part.half_extents.forward : part.radius;
            std::vector<FrameOffsetMm> points{part.a};
            if (part.shape == BodyPartShape::k_capsule || part.shape == BodyPartShape::k_cylinder) {
                points.push_back(part.b);
            }
            for (FrameOffsetMm const& point : points) {
                EXPECT_LE(magnitude(point.right) + er, radius)
                    << suit::name(t) << " kind " << static_cast<int>(part.kind);
                EXPECT_LE(magnitude(point.forward) + ef, radius)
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
                  chest.a.forward - chest.half_extents.forward + 20 * mm)
            << suit::name(t);
    }
}

TEST(BodyTest, VisorSitsOnTheHeadsForwardSide) {
    for (NamedBody const& body : allBodies()) {
        BodyPart const& head = center(body, BodyPartKind::k_head);
        BodyPart const& visor = center(body, BodyPartKind::k_visor);
        EXPECT_GT(visor.a.forward, head.a.forward) << body.name;
        EXPECT_EQ(visor.a.right, head.a.right) << body.name;
    }
}

// --- PLAN-suit-pack-and-arms: the tapered backpack ---

TEST(BodyTest, BackpackRearIsTheBackpacksRearFacePlane) {
    BodyProportions const p = handMadeProportions();
    BodyLandmarks const land = bodyLandmarks(p);
    BodyPart const& backpack =
        buildBody(p, handMadeEyeHeight())[toUnderlying(BodyPartKind::k_backpack)];
    EXPECT_EQ(land.backpack_rear, backpack.a.forward - backpack.half_extents.forward);
    for (suit::SuitType const t : k_suit_types) {
        BodyProportions const& q = suitGeometry(t).body_proportions;
        BodyPart const& pack = suitBody(t)[toUnderlying(BodyPartKind::k_backpack)];
        EXPECT_EQ(bodyLandmarks(q).backpack_rear, pack.a.forward - pack.half_extents.forward)
            << suit::name(t);
    }
}

TEST(BodyTest, OnlyTheBackpackIsTaperedAndItsTaperIsTheBottomHalfWidth) {
    for (suit::SuitType const t : k_suit_types) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        std::span<BodyPart const> const body = suitBody(t);
        for (BodyPart const& part : body) {
            if (part.kind == BodyPartKind::k_backpack) {
                EXPECT_EQ(part.shape, BodyPartShape::k_box) << suit::name(t);
                EXPECT_EQ(part.half_extents, p.backpack_half) << suit::name(t);
                EXPECT_EQ(part.taper_bottom_half_right, p.backpack_bottom_half_right)
                    << suit::name(t);
                EXPECT_GT(part.taper_bottom_half_right, 0 * mm) << suit::name(t);
                EXPECT_LE(part.taper_bottom_half_right, part.half_extents.right) << suit::name(t);
            } else {
                EXPECT_EQ(part.taper_bottom_half_right, 0 * mm)
                    << suit::name(t) << " kind " << static_cast<int>(part.kind);
            }
        }
    }
}

// The Design table of PLAN-suit-pack-and-arms (developer 2026-09-29): the pack rows are the
// documented contract.
TEST(SuitBodyTest, PackRowsAreTheDesignTable) {
    struct Row {
        suit::SuitType type;
        FrameOffsetMm half;
        MilliMeterI32 bottom;
    };
    for (Row const& row : {Row{suit::SuitType::k_light,
                               {.right = 140 * mm, .forward = 35 * mm, .up = 190 * mm},
                               110 * mm},
                           Row{suit::SuitType::k_medium,
                               {.right = 215 * mm, .forward = 50 * mm, .up = 220 * mm},
                               170 * mm},
                           Row{suit::SuitType::k_heavy,
                               {.right = 300 * mm, .forward = 65 * mm, .up = 250 * mm},
                               240 * mm}}) {
        BodyProportions const& p = suitGeometry(row.type).body_proportions;
        EXPECT_EQ(p.backpack_half, row.half) << suit::name(row.type);
        EXPECT_EQ(p.backpack_bottom_half_right, row.bottom) << suit::name(row.type);
    }
}

// A pack whose bottom face is narrower than its top, on otherwise suit proportions.
BodyProportions taperedProportions() {
    BodyProportions p = suitGeometry(suit::SuitType::k_medium).body_proportions;
    p.backpack_half.right = 200 * mm;
    p.backpack_bottom_half_right = 100 * mm;
    p.backpack_half.up = 200 * mm;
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
    EXPECT_EQ(backpackHalfRightAt(p, land.backpack_top), p.backpack_half.right);
    EXPECT_EQ(backpackHalfRightAt(p, land.backpack_top + 1 * mm), p.backpack_half.right);
    EXPECT_EQ(backpackHalfRightAt(p, land.backpack_top + 5000 * mm), p.backpack_half.right);
}

TEST(BackpackHalfRightAtTest, IsTheMeanAtTheMidHeight) {
    for (BodyProportions const& p :
         {taperedProportions(), suitGeometry(suit::SuitType::k_light).body_proportions,
          suitGeometry(suit::SuitType::k_heavy).body_proportions}) {
        BodyLandmarks const land = bodyLandmarks(p);
        MilliMeterI32 const mid = (land.backpack_bottom + land.backpack_top) / 2;
        MilliMeterI32 const mean = (p.backpack_bottom_half_right + p.backpack_half.right) / 2;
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
            EXPECT_LE(w, p.backpack_half.right);
            previous = w;
        }
    }
}

TEST(BackpackHalfRightAtTest, IsConstantForAnUntaperedPack) {
    BodyProportions p = taperedProportions();
    p.backpack_bottom_half_right = p.backpack_half.right;
    BodyLandmarks const land = bodyLandmarks(p);
    for (MilliMeterI32 up = land.backpack_bottom - 20 * mm; up <= land.backpack_top + 20 * mm;
         up += 7 * mm) {
        EXPECT_EQ(backpackHalfRightAt(p, up), p.backpack_half.right);
    }
}

}  // namespace
}  // namespace unbound
