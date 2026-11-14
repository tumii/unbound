#include "src/unbound/render/helmet_style_mesh.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>

#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// buildHelmetStyleMeshes and helmetStyleOutsideMm for k_compound_optics and across styles, against
// their Doxygen: relations per suit, no literal geometry. The CORE and MERC styles are tested in
// helmet_twin_domes_test.cc and helmet_slit_visor_test.cc.
namespace unbound::render3d {
namespace {

using render::HelmetStyle;
using V3 = std::array<double, 3>;

constexpr HelmetStyle k_compound = HelmetStyle::k_compound_optics;

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
V3 rfu(FrameOffsetMm const& o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }

FrameOffsetMm headJoint(suit::SuitType suit) {
    return suitSkeleton(suit).joint[toUnderlying(Bone::k_head)];
}

// Vertex position in the body frame `(right, forward, up)`.
V3 bodyPoint(EntityVertex const& v, suit::SuitType suit) {
    FrameOffsetMm const j = headJoint(suit);
    return {v.position[0] + mmOf(j.right), v.position[2] + mmOf(j.forward),
            v.position[1] + mmOf(j.up)};
}

double outside(suit::SuitType suit, HelmetStyle style, V3 const& p) {
    return helmetStyleOutsideMm(suit, style, p[0], p[1], p[2]);
}

BodyLandmarks landmarks(suit::SuitType suit) {
    return bodyLandmarks(suitGeometry(suit).body_proportions);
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

// A point a small step under the compound chin, on the centre line.
V3 justBelowTheCompoundChin(suit::SuitType suit) {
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

class HelmetStyleTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    suit::SuitType suit() const { return GetParam(); }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, HelmetStyleTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

// --- helmetStyleOutsideMm ---

TEST_P(HelmetStyleTest, TheCompoundDistanceIsTheHelmetShells) {
    V3 const head = rfu(landmarks(suit()).head_center);
    double const far = mmOf(landmarks(suit()).head_reach) * 4.0;
    for (V3 const& p :
         {head, V3{head[0] + far, head[1], head[2]}, justBelowTheCompoundChin(suit())}) {
        EXPECT_EQ(outside(suit(), k_compound, p), helmetShellOutsideMm(suit(), p[0], p[1], p[2]));
    }
}

// --- buildHelmetStyleMeshes: k_compound_optics ---

TEST_P(HelmetStyleTest, TheCompoundHelmetIsTheHelmetShellWithNoOptics) {
    HelmetMeshes const helmet = buildHelmetStyleMeshes(suit(), k_compound);
    expectIdentical(helmet.shell, buildHelmetShellMesh(suit()));
    EXPECT_TRUE(helmet.optics.vertices.empty());
    EXPECT_TRUE(helmet.optics.indices.empty());
}

TEST_P(HelmetStyleTest, TheOtherStylesAreTheSameAtBothQualities) {
    for (HelmetStyle const style : {k_compound, HelmetStyle::k_slit_visor}) {
        HelmetMeshes const high =
            buildHelmetStyleMeshes(suit(), style, render::MeshQuality::k_high);
        HelmetMeshes const ultra =
            buildHelmetStyleMeshes(suit(), style, render::MeshQuality::k_ultra);
        expectIdentical(ultra.shell, high.shell);
        expectIdentical(ultra.optics, high.optics);
    }
}

}  // namespace
}  // namespace unbound::render3d
