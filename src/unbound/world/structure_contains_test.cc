#include "src/unbound/world/structure_contains.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

#include "src/unbound/world/structure_primitive.hpp"

// structureContainsPoint's contract (PLAN-jetpack-blast, Phase A): per kind, the centre is
// inside, a point just outside each face is outside, and a point exactly on a face is inside
// (surface inclusive) -- plus each kind's own extra shape (wedge's cut-away corner, the pipe's
// bore/wall/arc-span/axial-length bounds).
namespace unbound {
namespace {

Vec3<double> pt(double x, double y, double z) { return {x, y, z}; }

StructurePrimitive box(double half_x, double half_y, double half_z) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = half_x;
    s.half_y_mm = half_y;
    s.half_z_mm = half_z;
    return s;
}

StructurePrimitive wedge(double half_x, double half_y, double half_z) {
    StructurePrimitive s;
    s.kind = StructureKind::k_wedge;
    s.half_x_mm = half_x;
    s.half_y_mm = half_y;
    s.half_z_mm = half_z;
    return s;
}

// A quarter pipe whose axis sits at world (0, 0, radius), so angle 0 (directly below the axis)
// lands exactly on the world origin and the sweep runs from there toward local +x -- the same
// convention surface_contact_test.cc's concaveQuarterPipe() uses. Concave (inner) shell is the
// ride surface at radius_mm; the wall extends thickness_mm outward to the outer shell.
StructurePrimitive concaveQuarterPipe(double radius, double thickness, double length) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_z_mm = radius;
    s.radius_mm = radius;
    s.sweep_rad = std::numbers::pi / 2.0;
    s.length_mm = length;
    s.thickness_mm = thickness;
    s.arc_concave = true;
    return s;
}

}  // namespace

// --- Box: axis-aligned half-extents, no slant. ---

TEST(StructureContainsPointTest, BoxCentreIsInside) {
    StructurePrimitive const s = box(1000.0, 500.0, 300.0);
    EXPECT_TRUE(structureContainsPoint(s, pt(0, 0, 0)));
}

TEST(StructureContainsPointTest, BoxJustOutsideEachFaceIsOutside) {
    StructurePrimitive const s = box(1000.0, 500.0, 300.0);
    EXPECT_FALSE(structureContainsPoint(s, pt(1001.0, 0, 0)));
    EXPECT_FALSE(structureContainsPoint(s, pt(-1001.0, 0, 0)));
    EXPECT_FALSE(structureContainsPoint(s, pt(0, 501.0, 0)));
    EXPECT_FALSE(structureContainsPoint(s, pt(0, -501.0, 0)));
    EXPECT_FALSE(structureContainsPoint(s, pt(0, 0, 301.0)));
    EXPECT_FALSE(structureContainsPoint(s, pt(0, 0, -301.0)));
}

TEST(StructureContainsPointTest, BoxFaceSurfaceIsInclusive) {
    StructurePrimitive const s = box(1000.0, 500.0, 300.0);
    EXPECT_TRUE(structureContainsPoint(s, pt(1000.0, 0, 0)));
    EXPECT_TRUE(structureContainsPoint(s, pt(-1000.0, 0, 0)));
    EXPECT_TRUE(structureContainsPoint(s, pt(0, 500.0, 0)));
    EXPECT_TRUE(structureContainsPoint(s, pt(0, -500.0, 0)));
    EXPECT_TRUE(structureContainsPoint(s, pt(0, 0, 300.0)));
    EXPECT_TRUE(structureContainsPoint(s, pt(0, 0, -300.0)));
}

// --- Wedge: a box whose top face slopes from -half_z at local -x up to +half_z at local +x. ---

TEST(StructureContainsPointTest, WedgeCentreIsInside) {
    // At local x=0 the ramp sits at z=0, so the centre (on the ramp itself) is inside.
    StructurePrimitive const s = wedge(1000.0, 500.0, 300.0);
    EXPECT_TRUE(structureContainsPoint(s, pt(0, 0, 0)));
}

TEST(StructureContainsPointTest, WedgeJustOutsideEachFaceIsOutside) {
    StructurePrimitive const s = wedge(1000.0, 500.0, 300.0);
    EXPECT_FALSE(structureContainsPoint(s, pt(1001.0, 0, 300.0)));    // beyond the footprint, +x
    EXPECT_FALSE(structureContainsPoint(s, pt(-1001.0, 0, -300.0)));  // beyond the footprint, -x
    EXPECT_FALSE(structureContainsPoint(s, pt(0, 501.0, 0)));         // beyond the footprint, +y
    EXPECT_FALSE(structureContainsPoint(s, pt(0, -501.0, 0)));        // beyond the footprint, -y
    EXPECT_FALSE(structureContainsPoint(s, pt(0, 0, -301.0)));        // below the flat bottom face
    EXPECT_FALSE(structureContainsPoint(s, pt(0, 0, 1.0)));           // just above the ramp at x=0
}

TEST(StructureContainsPointTest, WedgeFaceSurfaceIsInclusive) {
    StructurePrimitive const s = wedge(1000.0, 500.0, 300.0);
    EXPECT_TRUE(structureContainsPoint(s, pt(1000.0, 0, 0)));     // the tall (+x) side face
    EXPECT_TRUE(structureContainsPoint(s, pt(0, 500.0, 0)));      // a +y side face
    EXPECT_TRUE(structureContainsPoint(s, pt(0, 0, -300.0)));     // the flat bottom face
    EXPECT_TRUE(structureContainsPoint(s, pt(500.0, 0, 150.0)));  // exactly on the sloped ramp
}

// The corner the ramp chops off: within the box footprint and above the flat bottom, but above
// the (low, near -x) ramp surface there.
TEST(StructureContainsPointTest, WedgeCutAwayCornerIsOutside) {
    StructurePrimitive const s = wedge(1000.0, 500.0, 300.0);
    EXPECT_FALSE(structureContainsPoint(s, pt(-1000.0, 0, 0)));
}

// --- Pipe (k_arc): radial shell (bore/wall), sweep span, axial length. ---

TEST(StructureContainsPointTest, PipeBoreIsOutside) {
    StructurePrimitive const s = concaveQuarterPipe(1000.0, 300.0, 4000.0);
    EXPECT_FALSE(structureContainsPoint(s, pt(0, 0, 500.0)));  // r=500mm, inner shell is at 1000mm
}

TEST(StructureContainsPointTest, PipeWallIsInside) {
    StructurePrimitive const s = concaveQuarterPipe(1000.0, 300.0, 4000.0);
    EXPECT_TRUE(structureContainsPoint(s, pt(0, 0, -150.0)));  // r=1150mm, between 1000 and 1300
}

TEST(StructureContainsPointTest, PipeRadialShellSurfaceIsInclusive) {
    StructurePrimitive const s = concaveQuarterPipe(1000.0, 300.0, 4000.0);
    EXPECT_TRUE(structureContainsPoint(s, pt(0, 0, 0)));       // r=1000mm, the inner (ride) shell
    EXPECT_TRUE(structureContainsPoint(s, pt(0, 0, -300.0)));  // r=1300mm, the outer shell
}

TEST(StructureContainsPointTest, PipeBeyondTheArcSpanIsOutside) {
    StructurePrimitive const s = concaveQuarterPipe(1000.0, 300.0, 4000.0);
    // r=1150mm (within the wall band) at 135 degrees -- the sweep only covers [0, 90] degrees.
    double const r = 1150.0;
    double const theta = 3.0 * std::numbers::pi / 4.0;
    Vec3<double> const beyond_sweep{r * std::sin(theta), 0.0, 1000.0 - r * std::cos(theta)};
    EXPECT_FALSE(structureContainsPoint(s, beyond_sweep));
}

TEST(StructureContainsPointTest, PipeBeyondTheAxialLengthIsOutside) {
    StructurePrimitive const s = concaveQuarterPipe(1000.0, 300.0, 4000.0);
    // r=1150mm, angle 0 (within the wall band and the sweep), but 2500mm along the axis --
    // beyond the 4000mm length's +/-2000mm half-span.
    EXPECT_FALSE(structureContainsPoint(s, pt(0, 2500.0, -150.0)));
}

}  // namespace unbound
