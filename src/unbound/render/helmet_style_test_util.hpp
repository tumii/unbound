/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/helmet_style_mesh.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// Shared geometry helpers and the per-suit fixture for the helmet style tests; relations only, no
// literal geometry.
namespace unbound::render3d::helmet_test {

/// \brief A point or vector `(right, forward, up)` in millimetres.
using V3 = std::array<double, 3>;

using render::HelmetStyle;

/// \brief `a - b`.
inline V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }

/// \brief `a · b`.
inline double dot(V3 const& a, V3 const& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

/// \brief The distance between `a` and `b`.
inline double dist(V3 const& a, V3 const& b) { return std::sqrt(dot(sub(a, b), sub(a, b))); }

/// \brief `v` in millimetres.
inline double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
inline V3 rfu(FrameOffsetMm const& o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }

/// \brief `a` mirrored in `right`.
inline V3 mirrored(V3 const& a) { return {-a[0], a[1], a[2]}; }

/// \brief The head joint of `suit`.
inline FrameOffsetMm headJoint(suit::SuitType suit) {
    return suitSkeleton(suit).joint[toUnderlying(Bone::k_head)];
}

/// \brief The position of `v` (head-joint frame of a helmet mesh) in the body frame `(right,
/// forward, up)`.
inline V3 bodyPoint(EntityVertex const& v, suit::SuitType suit) {
    FrameOffsetMm const j = headJoint(suit);
    return {v.position[0] + mmOf(j.right), v.position[2] + mmOf(j.forward),
            v.position[1] + mmOf(j.up)};
}

/// \brief `helmetStyleOutsideMm(suit, style, ·)` at the body-frame point `p`.
inline double outside(suit::SuitType suit, HelmetStyle style, V3 const& p) {
    return helmetStyleOutsideMm(suit, style, p[0], p[1], p[2]);
}

/// \brief The body landmarks of `suit`.
inline BodyLandmarks landmarks(suit::SuitType suit) {
    return bodyLandmarks(suitGeometry(suit).body_proportions);
}

/// \brief The head part of `suit`'s core body.
inline BodyPart const& coreHead(suit::SuitType suit) {
    return suitCoreBody(suit)[toUnderlying(BodyPartKind::k_head)];
}

/// \brief Expects `a` and `b` to have the same indices and the same position, normal and tone at
/// every vertex.
inline void expectIdentical(EntityMeshData const& a, EntityMeshData const& b) {
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone) << i;
    }
}

/// \brief Expects every edge of `m` (positions rounded to 1e-3 mm) to have exactly one triangle
/// each way.
inline void expectClosed(EntityMeshData const& m) {
    using Key = std::tuple<long long, long long, long long>;
    auto const key = [&](std::uint32_t i) {
        auto const& p = m.vertices[i].position;
        return Key{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                   std::llround(p[2] * 1000.0)};
    };
    std::map<std::pair<Key, Key>, int> edges;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        for (std::size_t k = 0; k < 3; ++k) {
            Key const a = key(m.indices[t + k]);
            Key const b = key(m.indices[t + ((k + 1) % 3)]);
            if (a != b) ++edges[{a, b}];
        }
    }
    int bad = 0;
    for (auto const& [edge, count] : edges) {
        auto const reverse = edges.find({edge.second, edge.first});
        if (count != 1 || reverse == edges.end() || reverse->second != 1) ++bad;
    }
    EXPECT_EQ(bad, 0);
}

/// \brief Expects every vertex normal of `m` to be of unit length.
inline void expectUnitNormals(EntityMeshData const& m) {
    for (EntityVertex const& v : m.vertices) {
        V3 const n{v.normal[0], v.normal[1], v.normal[2]};
        EXPECT_NEAR(dot(n, n), 1.0, 1e-3);
    }
}

/// \brief Expects every vertex of `m` to have `tone`.
inline void expectTone(EntityMeshData const& m, MeshTone tone) {
    for (EntityVertex const& v : m.vertices) EXPECT_EQ(v.tone, static_cast<std::uint32_t>(tone));
}

/// \brief Expects every vertex of `m` mirrored in `x` to lie within `tolerance` of some vertex of
/// `m`.
inline void expectMirrored(EntityMeshData const& m, double tolerance) {
    using Cell = std::tuple<long long, long long, long long>;
    double const edge = std::max(tolerance, 1.0);
    auto const cell = [&](V3 const& p) {
        return Cell{std::llround(std::floor(p[0] / edge)), std::llround(std::floor(p[1] / edge)),
                    std::llround(std::floor(p[2] / edge))};
    };
    auto const at = [](EntityVertex const& v) {
        return V3{v.position[0], v.position[1], v.position[2]};
    };
    std::map<Cell, std::vector<V3>> grid;
    for (EntityVertex const& v : m.vertices) grid[cell(at(v))].push_back(at(v));
    double worst = 0.0;
    for (EntityVertex const& v : m.vertices) {
        V3 const q = mirrored(at(v));
        auto const [cx, cy, cz] = cell(q);
        double best = std::numeric_limits<double>::max();
        for (long long x = cx - 1; x <= cx + 1; ++x) {
            for (long long y = cy - 1; y <= cy + 1; ++y) {
                for (long long z = cz - 1; z <= cz + 1; ++z) {
                    auto const found = grid.find({x, y, z});
                    if (found == grid.end()) continue;
                    for (V3 const& p : found->second) best = std::min(best, dist(p, q));
                }
            }
        }
        worst = std::max(worst, best);
    }
    EXPECT_LE(worst, tolerance);
}

/// \brief A point a small step under the compound helmet's chin, on the centre line.
inline V3 justBelowTheCompoundChin(suit::SuitType suit) {
    EntityMeshData const shell = buildHelmetShellMesh(suit);
    V3 low = bodyPoint(shell.vertices.front(), suit);
    for (EntityVertex const& v : shell.vertices) {
        V3 const p = bodyPoint(v, suit);
        if (p[2] < low[2]) low = p;
    }
    V3 p{0.0, low[1], low[2]};
    while (helmetShellOutsideMm(suit, p[0], p[1], p[2]) <= 0.0) p[2] -= 0.5;
    p[2] -= 0.5;
    return p;
}

/// \brief The per-suit fixture: the parameter is the suit under test.
class HelmetStyleTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    /// \brief The suit under test.
    suit::SuitType suit() const { return GetParam(); }
};

}  // namespace unbound::render3d::helmet_test
