/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/anatomy_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/mannequin_mesh.hpp"
#include "src/unbound/render/neck_form.hpp"
#include "src/unbound/render/seat_form.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// Test contract for anatomy_mesh.hpp: the undersuit, helmet shell and hand meshes are closed, of
// their documented tone, on their solid's surface within one cell, deterministic and symmetric; the
// undersuit keeps its triangle budget. No cell size or triangle count is pinned.
namespace unbound::render3d {
namespace {

constexpr std::array<suit::SuitType, 3> k_suit_types = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

using V3 = std::array<double, 3>;

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

V3 pos(EntityVertex const& v) { return {v.position[0], v.position[1], v.position[2]}; }

double dist(V3 const& a, V3 const& b) {
    return std::sqrt(((a[0] - b[0]) * (a[0] - b[0])) + ((a[1] - b[1]) * (a[1] - b[1])) +
                     ((a[2] - b[2]) * (a[2] - b[2])));
}

// Body-frame (right, forward, up) of a mesh vertex in the frame of a bone whose rest joint is
// `joint` (mesh axes (x, y, z) = (right, up, forward)).
V3 bodyFramePoint(EntityVertex const& v, FrameOffsetMm const& joint) {
    return {v.position[0] + mmOf(joint.right), v.position[2] + mmOf(joint.forward),
            v.position[1] + mmOf(joint.up)};
}

FrameOffsetMm boneJoint(suit::SuitType suit, BodyPart const& part) {
    return suitSkeleton(suit).joint[toUnderlying(bodyPartBones(part.kind, part.side).bone)];
}

// Every geometric edge (positions rounded to 1e-3 mm) is shared by exactly two triangles.
void expectClosed(EntityMeshData const& m) {
    ASSERT_EQ(m.indices.size() % 3, 0u);
    using Key = std::tuple<long long, long long, long long>;
    auto const key = [&](std::uint32_t i) {
        V3 const p = pos(m.vertices[i]);
        return Key{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                   std::llround(p[2] * 1000.0)};
    };
    std::map<std::pair<Key, Key>, int> edges;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        for (int k = 0; k < 3; ++k) {
            ASSERT_LT(m.indices[t + k], m.vertices.size());
            Key const a = key(m.indices[t + k]);
            Key const b = key(m.indices[t + ((k + 1) % 3)]);
            ++edges[a < b ? std::pair{a, b} : std::pair{b, a}];
        }
    }
    int open = 0;
    for (auto const& [edge, count] : edges) open += count == 2 ? 0 : 1;
    EXPECT_EQ(open, 0);
}

void expectTone(EntityMeshData const& m, MeshTone tone) {
    int other = 0;
    for (EntityVertex const& v : m.vertices) {
        other += v.tone == static_cast<std::uint32_t>(tone) ? 0 : 1;
    }
    EXPECT_EQ(other, 0);
}

void expectIdentical(EntityMeshData const& a, EntityMeshData const& b) {
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone) << i;
    }
}

// The largest distance from a vertex of `m`, with its coordinates multiplied by `flip`, to the
// nearest vertex of `other`.
double worstMirrorGap(EntityMeshData const& m, EntityMeshData const& other, V3 const& flip) {
    double worst = 0.0;
    for (EntityVertex const& v : m.vertices) {
        V3 const p = pos(v);
        V3 const q{p[0] * flip[0], p[1] * flip[1], p[2] * flip[2]};
        double best = std::numeric_limits<double>::infinity();
        for (EntityVertex const& w : other.vertices) best = std::min(best, dist(q, pos(w)));
        worst = std::max(worst, best);
    }
    return worst;
}

std::size_t triangles(EntityMeshData const& m) { return m.indices.size() / 3; }

// --- undersuitCellMm, buildUndersuitPartMesh ---

TEST(UndersuitCellMmTest, IsTheMannequinCellOfTheAnatomyHost) {
    for (suit::SuitType const suit : k_suit_types) {
        std::span<BodyPart const> const core = suitCoreBody(suit);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (!hasAnatomy(core[i].kind)) continue;
            EXPECT_DOUBLE_EQ(undersuitCellMm(suit, i), mannequinCellMm(anatomyHost(suit, i)))
                << suit::name(suit) << " " << i;
        }
    }
}

class UndersuitPartMeshTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    void SetUp() override {
        std::span<BodyPart const> const core = suitCoreBody(GetParam());
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (hasAnatomy(core[i].kind)) m_meshes[i] = buildUndersuitPartMesh(GetParam(), i);
        }
    }
    std::array<EntityMeshData, k_body_part_max> m_meshes;
};

INSTANTIATE_TEST_SUITE_P(EverySuit, UndersuitPartMeshTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

TEST_P(UndersuitPartMeshTest, EveryAnatomyPartIsAClosedNonEmptyUndersuitMesh) {
    std::span<BodyPart const> const core = suitCoreBody(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (!hasAnatomy(core[i].kind)) continue;
        SCOPED_TRACE(i);
        ASSERT_FALSE(m_meshes[i].vertices.empty());
        ASSERT_FALSE(m_meshes[i].indices.empty());
        expectClosed(m_meshes[i]);
        expectTone(m_meshes[i], MeshTone::k_undersuit);
    }
}

TEST_P(UndersuitPartMeshTest, EveryVertexLiesWithinOneCellOfTheUndersuitSurface) {
    std::span<BodyPart const> const core = suitCoreBody(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (!hasAnatomy(core[i].kind)) continue;
        SCOPED_TRACE(i);
        double const cell = undersuitCellMm(GetParam(), i);
        FrameOffsetMm const joint = boneJoint(GetParam(), core[i]);
        // The pelvis carries the glutes: its solid is the smooth union with the seat form.
        bool const seated = core[i].kind == BodyPartKind::k_pelvis;
        double worst = 0.0;
        for (EntityVertex const& v : m_meshes[i].vertices) {
            V3 const p = bodyFramePoint(v, joint);
            double value = undersuitOutsideMm(GetParam(), i, p[0], p[1], p[2]);
            if (seated) {
                double const seat = seatJoinOutsideMm(GetParam(), p[0], p[1], p[2]);
                double const h = std::max(k_seat_blend_mm - std::fabs(value - seat), 0.0);
                value = std::min(value, seat) - (h * h / (4.0 * k_seat_blend_mm));
            }
            if (core[i].kind == BodyPartKind::k_yoke) {
                // The yoke carries the neck fillets: its solid is the smooth union with the form.
                double const form = neckFormOutsideMm(GetParam(), p[0], p[1], p[2]);
                double const h = std::max(k_neck_fillet_blend_mm - std::fabs(value - form), 0.0);
                value = std::min(value, form) - (h * h / (4.0 * k_neck_fillet_blend_mm));
            }
            worst = std::max(worst, std::fabs(value));
        }
        EXPECT_LE(worst, cell);
    }
}

// The pelvis base carries the glutes: its mesh reaches past the thighs' back plane by at least half
// the bulge, and spans the seat form's bounds within a cell on every side.
TEST_P(UndersuitPartMeshTest, ThePelvisMeshReachesBehindTheHipsOverTheSeatForm) {
    std::span<BodyPart const> const core = suitCoreBody(GetParam());
    double const t = mmOf(suitGeometry(GetParam()).body_proportions.thigh_radius.start);
    double back_plane = 0.0;
    for (BodyPart const& part : core) {
        if (part.kind == BodyPartKind::k_hip_joint && part.side == BodySide::k_right) {
            back_plane = mmOf(part.a.forward) - t;
        }
    }
    SeatBounds const seat = seatFormBounds(GetParam());
    int pelvis_parts = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (core[i].kind != BodyPartKind::k_pelvis) continue;
        ++pelvis_parts;
        double const cell = undersuitCellMm(GetParam(), i);
        FrameOffsetMm const joint = boneJoint(GetParam(), core[i]);
        double const big = std::numeric_limits<double>::max();
        V3 lo{big, big, big};
        V3 hi{-big, -big, -big};
        for (EntityVertex const& v : m_meshes[i].vertices) {
            V3 const p = bodyFramePoint(v, joint);
            for (std::size_t k = 0; k < 3; ++k) {
                lo[k] = std::min(lo[k], p[k]);
                hi[k] = std::max(hi[k], p[k]);
            }
        }
        EXPECT_LE(lo[1], back_plane - (0.5 * k_seat_bulge_share * t));
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_LE(lo[k], seat.low[k] + cell) << k;
            EXPECT_GE(hi[k], seat.high[k] - cell) << k;
        }
    }
    EXPECT_EQ(pelvis_parts, 1);
}

TEST_P(UndersuitPartMeshTest, TwoBuildsAreIdentical) {
    std::span<BodyPart const> const core = suitCoreBody(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (!hasAnatomy(core[i].kind)) continue;
        SCOPED_TRACE(i);
        expectIdentical(buildUndersuitPartMesh(GetParam(), i), m_meshes[i]);
    }
}

TEST_P(UndersuitPartMeshTest, ALeftPartIsItsRightTwinMirroredInXWithinOneCell) {
    std::span<BodyPart const> const core = suitCoreBody(GetParam());
    int pairs = 0;
    for (std::size_t l = 0; l < k_body_part_max; ++l) {
        if (core[l].side != BodySide::k_left || !hasAnatomy(core[l].kind)) continue;
        for (std::size_t r = 0; r < k_body_part_max; ++r) {
            if (core[r].side != BodySide::k_right || core[r].kind != core[l].kind) continue;
            ++pairs;
            SCOPED_TRACE(l);
            double const cell = undersuitCellMm(GetParam(), r);
            EXPECT_LE(worstMirrorGap(m_meshes[l], m_meshes[r], {-1.0, 1.0, 1.0}), cell);
            EXPECT_LE(worstMirrorGap(m_meshes[r], m_meshes[l], {-1.0, 1.0, 1.0}), cell);
        }
    }
    EXPECT_GT(pairs, 0);
}

TEST_P(UndersuitPartMeshTest, TheSuitsUndersuitKeepsItsTriangleBudget) {
    std::size_t total = 0;
    for (EntityMeshData const& m : m_meshes) total += triangles(m);
    EXPECT_GT(total, 0u);
    EXPECT_LE(total, k_undersuit_suit_triangle_max);
}

// --- buildHelmetShellMesh ---

TEST(HelmetShellMeshTest, IsAClosedPrimaryMeshOnTheShellWithinOneCellAndDeterministic) {
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        EntityMeshData const m = buildHelmetShellMesh(suit);
        ASSERT_FALSE(m.vertices.empty());
        expectClosed(m);
        expectTone(m, MeshTone::k_primary);
        std::span<BodyPart const> const core = suitCoreBody(suit);
        BodyPart const& head = core[toUnderlying(BodyPartKind::k_head)];
        ASSERT_EQ(head.kind, BodyPartKind::k_head);
        MilliMeterI32 const grow =
            suitGeometry(suit).body_proportions.inflation - armorLayout(suit).plate_thickness;
        double const cell = mannequinCellMm(inflatedPart(head, grow));
        FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(Bone::k_head)];
        double worst = 0.0;
        for (EntityVertex const& v : m.vertices) {
            V3 const p = bodyFramePoint(v, joint);
            worst = std::max(worst, std::fabs(helmetShellOutsideMm(suit, p[0], p[1], p[2])));
        }
        EXPECT_LE(worst, cell);
        expectIdentical(buildHelmetShellMesh(suit), m);
    }
}

// --- buildHandPartMesh ---

constexpr std::array<HandPart, k_hand_part_count> k_hand_parts = {
    HandPart::k_palm,           HandPart::k_thumb_proximal, HandPart::k_thumb_distal,
    HandPart::k_index_proximal, HandPart::k_index_distal,   HandPart::k_mitt_proximal,
    HandPart::k_mitt_distal};

// The documented half extents `(x, y, z)` (right, up, forward) of hand box `part`, mm.
V3 handHalfExtents(suit::SuitType suit, HandPart part) {
    HandGeometry const& g = suitHand(suit);
    if (part == HandPart::k_palm) {
        return {mmOf(g.palm_half.right), mmOf(g.palm_half.up), mmOf(g.palm_half.forward)};
    }
    auto const p = static_cast<std::size_t>(toUnderlying(part));
    DigitGeometry const& d = g.digits[(p - 1) / 2];
    double const length = mmOf(p % 2 == 1 ? d.proximal_length : d.distal_length);
    return {mmOf(d.half_width), mmOf(d.half_thickness), length / 2.0};
}

// The rounded box the header names: half extents mapped to (right, forward, up) = (x, z, y), the
// digit half lengths truncated to whole mm (BodyPart is integer mm), rounding t_d * 4 / 5.
BodyPart handBox(suit::SuitType suit, HandPart part) {
    V3 const h = handHalfExtents(suit, part);
    MilliMeterI32 const t_d = suitHand(suit).digits[1].half_thickness;
    auto const whole = [](double v) { return static_cast<int>(v) * mm; };
    return BodyPart{
        .kind = BodyPartKind::k_hand,
        .side = BodySide::k_right,
        .shape = BodyPartShape::k_box,
        .a = {},
        .b = {},
        .radius = 0 * mm,
        .half_extents = {.right = whole(h[0]), .forward = whole(h[2]), .up = whole(h[1])},
        .rounding = t_d * k_hand_rounding_numerator / k_hand_rounding_denominator};
}

TEST(HandPartMeshTest, EveryBoxIsAClosedUndersuitMeshOnItsRoundedBox) {
    for (suit::SuitType const suit : k_suit_types) {
        for (HandPart const part : k_hand_parts) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " part " +
                         std::to_string(static_cast<int>(part)));
            EntityMeshData const m = buildHandPartMesh(suit, part);
            ASSERT_FALSE(m.vertices.empty());
            expectClosed(m);
            expectTone(m, MeshTone::k_undersuit);
            BodyPart const box = handBox(suit, part);
            double const cell = mannequinCellMm(box) + 0.5;
            double worst = 0.0;
            V3 extent{0.0, 0.0, 0.0};
            for (EntityVertex const& v : m.vertices) {
                V3 const p = pos(v);
                worst = std::max(worst, std::fabs(bodyPartOutsideMm(box, p[0], p[2], p[1])));
                for (int k = 0; k < 3; ++k) extent[k] = std::max(extent[k], std::fabs(p[k]));
            }
            EXPECT_LE(worst, cell);
            V3 const h = handHalfExtents(suit, part);
            for (int k = 0; k < 3; ++k) EXPECT_NEAR(extent[k], h[k], cell) << "axis " << k;
            expectIdentical(buildHandPartMesh(suit, part), m);
        }
    }
}

TEST(HandPartMeshTest, EveryBoxIsSymmetricUnderNegatingAnyOneAxis) {
    for (suit::SuitType const suit : k_suit_types) {
        for (HandPart const part : k_hand_parts) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " part " +
                         std::to_string(static_cast<int>(part)));
            EntityMeshData const m = buildHandPartMesh(suit, part);
            double const cell = mannequinCellMm(handBox(suit, part));
            for (V3 const& flip : {V3{-1, 1, 1}, V3{1, -1, 1}, V3{1, 1, -1}}) {
                EXPECT_LE(worstMirrorGap(m, m, flip), cell);
            }
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
