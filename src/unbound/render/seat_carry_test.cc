/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/seat_carry.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/female_form.hpp"
#include "src/unbound/render/rigid_blend.hpp"
#include "src/unbound/render/seat_form.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"

// seat_carry.hpp against its Doxygen, on every suit and gender: the weight's documented zeros and
// ones, its range, symmetry and continuity; the bake's per-vertex rule; the carry frames at rest
// and with a swung thigh, and the rest pose drawing every baked vertex where the rigid pelvis does.
// No interior weight and no millimetre pinned: every point is named from the forms and parts.
namespace unbound::render3d {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<Gender, 2> k_genders = {Gender::k_male, Gender::k_female};

using V3 = std::array<double, 3>;

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

BodyPart rightPart(suit::SuitType suit, Gender gender, BodyPartKind kind) {
    for (BodyPart const& part : genderCoreBody(suit, gender)) {
        if (part.kind == kind && part.side == BodySide::k_right) return part;
    }
    ADD_FAILURE() << "no right part";
    return {};
}

// The quantities the weight's brief names: H, Th, the glute centre c and radii r.
struct Rule {
    V3 hip{};
    BodyPart thigh{};
    V3 c{};
    V3 r{};
};

Rule ruleOf(suit::SuitType suit, Gender gender) {
    Rule rule;
    BodyPart const hip = rightPart(suit, gender, BodyPartKind::k_hip_joint);
    rule.hip = {mmOf(hip.a.right), mmOf(hip.a.forward), mmOf(hip.a.up)};
    rule.thigh = rightPart(suit, gender, BodyPartKind::k_thigh);
    if (gender == Gender::k_female) {
        EggForm const g = femaleGluteForm(suit);
        rule.c = g.center;
        rule.r = g.radii;
    } else {
        SeatForm const g = seatForm(suit);
        rule.c = g.center;
        rule.r = g.radii;
    }
    return rule;
}

SeatBounds boundsOf(suit::SuitType suit, Gender gender) {
    return gender == Gender::k_female ? femaleSeatJoinBounds(suit) : seatJoinBounds(suit);
}

// Grid points of `b` with `n` steps per axis.
std::vector<V3> gridOver(SeatBounds const& b, int n) {
    std::vector<V3> out;
    for (int i = 0; i <= n; ++i) {
        for (int j = 0; j <= n; ++j) {
            for (int k = 0; k <= n; ++k) {
                out.push_back({b.low[0] + ((b.high[0] - b.low[0]) * i / n),
                               b.low[1] + ((b.high[1] - b.low[1]) * j / n),
                               b.low[2] + ((b.high[2] - b.low[2]) * k / n)});
            }
        }
    }
    return out;
}

// The thigh's axis point at the middle of its two end centres, moved to forward `forward`.
V3 thighMid(Rule const& rule, double forward) {
    BodyPart const& t = rule.thigh;
    return {mmOf(t.a.right), forward, 0.5 * (mmOf(t.a.up) + mmOf(t.b.up))};
}

// --- seatCarryWeight ---

TEST(SeatCarryWeightTest, ZeroOnTheMidline) {
    for (suit::SuitType const suit : k_suits) {
        for (Gender const gender : k_genders) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " " << genderName(gender));
            for (V3 const& p : gridOver(boundsOf(suit, gender), 12)) {
                EXPECT_EQ(seatCarryWeight(suit, gender, 0.0, p[1], p[2]), 0.0);
            }
        }
    }
}

TEST(SeatCarryWeightTest, ZeroOnAndInFrontOfTheHipPlane) {
    for (suit::SuitType const suit : k_suits) {
        for (Gender const gender : k_genders) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " " << genderName(gender));
            Rule const rule = ruleOf(suit, gender);
            for (V3 const& p : gridOver(boundsOf(suit, gender), 12)) {
                for (double const ahead : {0.0, 1.0, 40.0}) {
                    double const f = rule.hip[1] + ahead;
                    EXPECT_EQ(seatCarryWeight(suit, gender, p[0], f, p[2]), 0.0);
                    EXPECT_EQ(seatCarryWeight(suit, gender, -p[0], f, p[2]), 0.0);
                }
            }
        }
    }
}

TEST(SeatCarryWeightTest, OneInsideTheThighBehindHalfwayToTheGlute) {
    for (suit::SuitType const suit : k_suits) {
        for (Gender const gender : k_genders) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " " << genderName(gender));
            Rule const rule = ruleOf(suit, gender);
            V3 const p = thighMid(rule, (0.5 * (rule.hip[1] + rule.c[1])) - 1.0);
            ASSERT_LT(bodyPartOutsideMm(rule.thigh, p[0], p[1], p[2]), 0.0);
            ASSERT_GE(p[0], rule.c[0] / 2.0);
            EXPECT_NEAR(seatCarryWeight(suit, gender, p[0], p[1], p[2]), 1.0, 1e-12);
            EXPECT_NEAR(seatCarryWeight(suit, gender, -p[0], p[1], p[2]), 1.0, 1e-12);
        }
    }
}

TEST(SeatCarryWeightTest, ZeroTwoGluteHeightsOutsideTheThigh) {
    for (suit::SuitType const suit : k_suits) {
        for (Gender const gender : k_genders) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " " << genderName(gender));
            Rule const rule = ruleOf(suit, gender);
            double const reach = (2.0 * rule.r[2]) + 1.0;
            V3 p = thighMid(rule, (0.5 * (rule.hip[1] + rule.c[1])) - 1.0);
            // Walk outward until the point lies at least the reach outside the thigh solid.
            int guard = 0;
            while (bodyPartOutsideMm(rule.thigh, p[0], p[1], p[2]) < reach && guard++ < 10000) {
                p[0] += 0.25;
            }
            ASSERT_GE(bodyPartOutsideMm(rule.thigh, p[0], p[1], p[2]), reach);
            EXPECT_EQ(seatCarryWeight(suit, gender, p[0], p[1], p[2]), 0.0);
            EXPECT_EQ(seatCarryWeight(suit, gender, -p[0], p[1], p[2]), 0.0);
            // And behind and below: the reach holds whichever way the point leaves the thigh.
            V3 q = thighMid(rule, (0.5 * (rule.hip[1] + rule.c[1])) - 1.0);
            guard = 0;
            while (bodyPartOutsideMm(rule.thigh, q[0], q[1], q[2]) < reach && guard++ < 10000) {
                q[1] -= 0.25;
            }
            ASSERT_GE(bodyPartOutsideMm(rule.thigh, q[0], q[1], q[2]), reach);
            EXPECT_EQ(seatCarryWeight(suit, gender, q[0], q[1], q[2]), 0.0);
        }
    }
}

TEST(SeatCarryWeightTest, StaysInTheUnitIntervalOverTheSeat) {
    for (suit::SuitType const suit : k_suits) {
        for (Gender const gender : k_genders) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " " << genderName(gender));
            for (V3 const& p : gridOver(boundsOf(suit, gender), 24)) {
                double const w = seatCarryWeight(suit, gender, p[0], p[1], p[2]);
                EXPECT_GE(w, 0.0);
                EXPECT_LE(w, 1.0);
            }
        }
    }
}

TEST(SeatCarryWeightTest, IsEvenInRight) {
    for (suit::SuitType const suit : k_suits) {
        for (Gender const gender : k_genders) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " " << genderName(gender));
            for (V3 const& p : gridOver(boundsOf(suit, gender), 24)) {
                EXPECT_EQ(seatCarryWeight(suit, gender, p[0], p[1], p[2]),
                          seatCarryWeight(suit, gender, -p[0], p[1], p[2]));
            }
        }
    }
}

TEST(SeatCarryWeightTest, ChangesLittleBetweenNeighboursOneMillimetreApart) {
    for (suit::SuitType const suit : k_suits) {
        for (Gender const gender : k_genders) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " " << genderName(gender));
            SeatBounds const b = boundsOf(suit, gender);
            // The largest change the documented rule allows per millimetre: each factor is an `S`
            // (slope at most 3/2) of a term whose slope is at most 1 / (2 r[2]) (the outside
            // distance), 2 / c[0] and 2 / (H.forward - c[1]); each factor lies in [0, 1].
            Rule const rule = ruleOf(suit, gender);
            double const step = 1.5 * ((1.0 / (2.0 * rule.r[2])) + (2.0 / rule.c[0]) +
                                       (2.0 / (rule.hip[1] - rule.c[1]))) +
                                1e-9;
            // Lines at 1 mm steps along each axis through a coarse grid of the bounds.
            for (V3 const& start : gridOver(b, 8)) {
                for (int axis = 0; axis < 3; ++axis) {
                    V3 p = start;
                    p[axis] = b.low[axis];
                    double prev = seatCarryWeight(suit, gender, p[0], p[1], p[2]);
                    while (p[axis] + 1.0 <= b.high[axis]) {
                        p[axis] += 1.0;
                        double const w = seatCarryWeight(suit, gender, p[0], p[1], p[2]);
                        ASSERT_LE(std::abs(w - prev), step)
                            << "axis " << axis << " at " << p[0] << ", " << p[1] << ", " << p[2];
                        prev = w;
                    }
                }
            }
            // And across the midline from the left side to the right.
            for (V3 const& start : gridOver(b, 8)) {
                double prev = seatCarryWeight(suit, gender, -20.0, start[1], start[2]);
                for (double r = -19.0; r <= 20.0; r += 1.0) {
                    double const w = seatCarryWeight(suit, gender, r, start[1], start[2]);
                    ASSERT_LE(std::abs(w - prev), step);
                    prev = w;
                }
            }
        }
    }
}

// --- bakeSeatCarry ---

FrameOffsetMm pelvisJoint(suit::SuitType suit) {
    return suitSkeleton(suit).joint[toUnderlying(Bone::k_pelvis)];
}

// A pelvis-local mesh: a grid over the seat bounds (and a margin) with mixed original tones, some
// with blend bits already set, and indices over it.
EntityMeshData seatGridMesh(suit::SuitType suit, Gender gender) {
    SeatBounds b = boundsOf(suit, gender);
    for (int a = 0; a < 3; ++a) {
        b.low[a] -= 40.0;
        b.high[a] += 40.0;
    }
    FrameOffsetMm const j = pelvisJoint(suit);
    EntityMeshData mesh;
    std::uint32_t n = 0;
    for (V3 const& p : gridOver(b, 14)) {
        EntityVertex v;
        v.position = {static_cast<float>(p[0] - mmOf(j.right)),
                      static_cast<float>(p[2] - mmOf(j.up)),
                      static_cast<float>(p[1] - mmOf(j.forward))};
        v.normal = {0.0f, 0.6f, 0.8f};
        std::array<std::uint32_t, 4> const tones = {0u, 0x87u, 0xC1u | 0x1FF00u,
                                                    0xFFFE0000u | 0x45u};
        v.tone = tones[n % tones.size()];
        v.skin_ring = {0.25f * static_cast<float>(n % 5), 0.5f};
        v.skin_girth_mm = 300.0f + static_cast<float>(n % 7);
        v.skin_t_mm = 12.0f * static_cast<float>(n % 3);
        mesh.vertices.push_back(v);
        mesh.indices.push_back(n);
        ++n;
    }
    return mesh;
}

TEST(BakeSeatCarryTest, EachToneIsTheBlendToneOfItsBodyPointsWeight) {
    for (suit::SuitType const suit : k_suits) {
        for (Gender const gender : k_genders) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " " << genderName(gender));
            EntityMeshData const before = seatGridMesh(suit, gender);
            EntityMeshData after = before;
            bakeSeatCarry(after, suit, gender);
            ASSERT_EQ(after.vertices.size(), before.vertices.size());
            FrameOffsetMm const j = pelvisJoint(suit);
            std::size_t weighted = 0;
            for (std::size_t i = 0; i < before.vertices.size(); ++i) {
                EntityVertex const& v = before.vertices[i];
                double const x = v.position[0];
                double const w =
                    seatCarryWeight(suit, gender, mmOf(j.right) + x,
                                    mmOf(j.forward) + v.position[2], mmOf(j.up) + v.position[1]);
                EXPECT_EQ(after.vertices[i].tone, blendTone(v.tone, w, x < 0.0)) << "vertex " << i;
                if (blendWeightOf(after.vertices[i].tone) > 0.0) ++weighted;
            }
            EXPECT_GT(weighted, 0u);
        }
    }
}

TEST(BakeSeatCarryTest, KeepsPositionsNormalsSkinFieldsAndIndices) {
    for (suit::SuitType const suit : k_suits) {
        for (Gender const gender : k_genders) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " " << genderName(gender));
            EntityMeshData const before = seatGridMesh(suit, gender);
            EntityMeshData after = before;
            bakeSeatCarry(after, suit, gender);
            EXPECT_EQ(after.indices, before.indices);
            ASSERT_EQ(after.vertices.size(), before.vertices.size());
            for (std::size_t i = 0; i < before.vertices.size(); ++i) {
                EntityVertex const& a = after.vertices[i];
                EntityVertex const& b = before.vertices[i];
                EXPECT_EQ(a.position, b.position);
                EXPECT_EQ(a.normal, b.normal);
                EXPECT_EQ(a.skin_ring, b.skin_ring);
                EXPECT_EQ(a.skin_girth_mm, b.skin_girth_mm);
                EXPECT_EQ(a.skin_t_mm, b.skin_t_mm);
            }
        }
    }
}

TEST(BakeSeatCarryTest, AMeshWhollyInFrontOfTheHipPlaneKeepsEveryTone) {
    for (suit::SuitType const suit : k_suits) {
        for (Gender const gender : k_genders) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " " << genderName(gender));
            Rule const rule = ruleOf(suit, gender);
            FrameOffsetMm const j = pelvisJoint(suit);
            EntityMeshData mesh = seatGridMesh(suit, gender);
            // Push every vertex in front of the hip plane; keep tones without blend bits.
            double const front = rule.hip[1] + 1.0 - mmOf(j.forward);
            for (EntityVertex& v : mesh.vertices) {
                v.position[2] = static_cast<float>(front) + std::abs(v.position[2]);
                v.tone &= ~0x1FF00u;
            }
            EntityMeshData baked = mesh;
            bakeSeatCarry(baked, suit, gender);
            for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
                EXPECT_EQ(baked.vertices[i].tone, mesh.vertices[i].tone) << "vertex " << i;
            }
        }
    }
}

// --- seatCarryFrames ---

PlayerState restAgent(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -300 * mm, 40 * mm};
    state.live.body.prev_position = state.live.body.position;
    return state;
}

std::size_t partIndex(BodyPartPoses const& poses, BodyPartKind kind, BodySide side) {
    for (std::size_t i = 0; i < poses.count; ++i) {
        if (poses.parts[i].kind == kind && poses.parts[i].side == side) return i;
    }
    ADD_FAILURE() << "no part";
    return 0;
}

double mmOfLength(Length v) { return v.numerical_value_in(mm); }

void expectFrameNear(CarryFrame const& got, unbound::Vec3<Length> const& origin,
                     unbound::Vec3<double> const& right, unbound::Vec3<double> const& up,
                     unbound::Vec3<double> const& forward, double origin_tol, double axis_tol) {
    EXPECT_NEAR(mmOfLength(got.origin.x), mmOfLength(origin.x), origin_tol);
    EXPECT_NEAR(mmOfLength(got.origin.y), mmOfLength(origin.y), origin_tol);
    EXPECT_NEAR(mmOfLength(got.origin.z), mmOfLength(origin.z), origin_tol);
    for (auto const& [g, w] :
         {std::pair{got.right, right}, std::pair{got.up, up}, std::pair{got.forward, forward}}) {
        EXPECT_NEAR(g.x, w.x, axis_tol);
        EXPECT_NEAR(g.y, w.y, axis_tol);
        EXPECT_NEAR(g.z, w.z, axis_tol);
    }
}

unbound::Vec3<double> const k_aim{0.6, 0.8, 0.0};

TEST(SeatCarryFramesTest, AtRestBothFramesAreThePelvisFrame) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        for (BodyLayer const layer : {BodyLayer::k_drawn, BodyLayer::k_core}) {
            PlayerState const state = restAgent(suit);
            BodyPartPoses const poses =
                bodyPartPosesOn(state, restSkeletonPose(state, k_aim), layer);
            BodyPartPose const& pelvis =
                poses.parts[partIndex(poses, BodyPartKind::k_pelvis, BodySide::k_center)];
            SeatCarry const carry = seatCarryFrames(suit, poses);
            for (CarryFrame const* f : {&carry.right, &carry.left}) {
                expectFrameNear(*f, pelvis.frame_origin, pelvis.frame_right, pelvis.frame_up,
                                pelvis.frame_forward, 1e-6, 1e-9);
            }
        }
    }
}

unbound::Vec3<double> turned(unbound::Vec3<double> v, unbound::Vec3<double> axis, double angle) {
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    unbound::Vec3<double> const k{(axis.y * v.z) - (axis.z * v.y), (axis.z * v.x) - (axis.x * v.z),
                                  (axis.x * v.y) - (axis.y * v.x)};
    double const d = (axis.x * v.x) + (axis.y * v.y) + (axis.z * v.z);
    return {(v.x * c) + (k.x * s) + (axis.x * d * (1 - c)),
            (v.y * c) + (k.y * s) + (axis.y * d * (1 - c)),
            (v.z * c) + (k.z * s) + (axis.z * d * (1 - c))};
}

TEST(SeatCarryFramesTest, ASwungRightThighCarriesTheRightFrameAndLeavesTheLeft) {
    double const angle = 55.0 * std::numbers::pi / 180.0;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = restAgent(suit);
        BodyPartPoses poses = bodyPartPoses(state, k_aim);
        SeatCarry const before = seatCarryFrames(suit, poses);
        BodyPartPose& thigh =
            poses.parts[partIndex(poses, BodyPartKind::k_thigh, BodySide::k_right)];
        unbound::Vec3<double> const axis = thigh.frame_right;
        thigh.frame_up = turned(thigh.frame_up, axis, angle);
        thigh.frame_forward = turned(thigh.frame_forward, axis, angle);
        SeatCarry const after = seatCarryFrames(suit, poses);

        // The right frame has the thigh's axes and maps the thigh joint's pelvis-local offset
        // onto the thigh's posed origin.
        Skeleton const& skel = suitSkeleton(suit);
        FrameOffsetMm const jp = skel.joint[toUnderlying(Bone::k_pelvis)];
        FrameOffsetMm const jt = skel.joint[toUnderlying(Bone::k_right_thigh)];
        double const o_r = mmOf(jt.right) - mmOf(jp.right);
        double const o_f = mmOf(jt.forward) - mmOf(jp.forward);
        double const o_u = mmOf(jt.up) - mmOf(jp.up);
        CarryFrame const& r = after.right;
        for (int c = 0; c < 3; ++c) {
            auto comp = [c](unbound::Vec3<double> const& v) {
                return c == 0 ? v.x : (c == 1 ? v.y : v.z);
            };
            auto comp_l = [c](unbound::Vec3<Length> const& v) {
                return mmOfLength(c == 0 ? v.x : (c == 1 ? v.y : v.z));
            };
            double const mapped = comp_l(r.origin) + (comp(r.right) * o_r) +
                                  (comp(r.forward) * o_f) + (comp(r.up) * o_u);
            EXPECT_NEAR(mapped, comp_l(thigh.frame_origin), 1e-6) << "component " << c;
        }
        expectFrameNear(r, r.origin, thigh.frame_right, thigh.frame_up, thigh.frame_forward, 0.0,
                        1e-12);
        expectFrameNear(after.left, before.left.origin, before.left.right, before.left.up,
                        before.left.forward, 1e-9, 1e-12);
    }
}

// --- the rest pose through the blend ---

RigidFrame rigidOf(unbound::Vec3<Length> const& origin, unbound::Vec3<double> const& right,
                   unbound::Vec3<double> const& up, unbound::Vec3<double> const& forward) {
    return RigidFrame{
        .origin_mm = {mmOfLength(origin.x), mmOfLength(origin.y), mmOfLength(origin.z)},
        .right = {right.x, right.y, right.z},
        .up = {up.x, up.y, up.z},
        .forward = {forward.x, forward.y, forward.z}};
}

RigidFrame rigidOf(CarryFrame const& f) { return rigidOf(f.origin, f.right, f.up, f.forward); }

TEST(SeatCarryRestTest, EveryBakedVertexDrawsWithinAHundredthOfAMillimetreOfItsRigidPlace) {
    for (suit::SuitType const suit : k_suits) {
        for (Gender const gender : k_genders) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " " << genderName(gender));
            PlayerState const state = restAgent(suit);
            BodyPartPoses const poses = bodyPartPoses(state, k_aim);
            BodyPartPose const& pelvis =
                poses.parts[partIndex(poses, BodyPartKind::k_pelvis, BodySide::k_center)];
            RigidFrame const frame = rigidOf(pelvis.frame_origin, pelvis.frame_right,
                                             pelvis.frame_up, pelvis.frame_forward);
            SeatCarry const seat = seatCarryFrames(suit, poses);
            CarryFrames const carry{rigidOf(seat.right), rigidOf(seat.left)};
            EntityMeshData mesh = seatGridMesh(suit, gender);
            bakeSeatCarry(mesh, suit, gender);
            for (EntityVertex const& v : mesh.vertices) {
                if (blendWeightOf(v.tone) == 0.0) continue;
                Vec3 const got = blendedMeshPoint(frame, carry, v.position, v.tone);
                Vec3 const rigid = blendedMeshPoint(frame, carry, v.position, 0u);
                EXPECT_NEAR(got.x, rigid.x, 0.01);
                EXPECT_NEAR(got.y, rigid.y, 0.01);
                EXPECT_NEAR(got.z, rigid.z, 0.01);
            }
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
