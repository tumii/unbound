/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/helmet_style_mesh.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>

#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/helmet_style_test_util.hpp"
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

using helmet_test::expectIdentical;
using helmet_test::HelmetStyleTest;
using helmet_test::justBelowTheCompoundChin;
using helmet_test::landmarks;
using helmet_test::mmOf;
using helmet_test::outside;
using helmet_test::rfu;
using helmet_test::V3;
using render::HelmetStyle;

constexpr HelmetStyle k_compound = HelmetStyle::k_compound_optics;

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
