/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/step_up.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/body_contacts.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/first_hit.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The step-up rule's pure queries (classifyLedgeContact, ledgeAwareNormal, horizontalUnit,
// capsuleContacts, capsuleClearOf,
// stepLift, uprightBody, stepRise, verticalWay, wallSeparation) on real contacts from
// queryStructureContacts, and their effect on resolveBodyContacts, classifyStructureSupport and
// skiSurfaceWithin. Relations only: the one literal is the documented k_step_height_mm boundary
// (149 / 151 mm).
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

double rMm(Capsule const& c) { return c.radiusMm().numerical_value_in(mm); }
double hMm(Capsule const& c) { return c.heightMm().numerical_value_in(mm); }

Vec3<Length> at(double x, double y, double z) { return Vec3<Length>{x * mm, y * mm, z * mm}; }

Vec3<Length> raised(Vec3<Length> const& p, Length dz) { return Vec3<Length>{p.x, p.y, p.z + dz}; }

// A box whose -x face is at `near_x`, spanning [bottom, top] in z, `length` along +x.
StructurePrimitive box(double near_x, double bottom, double top, double length = 6000.0,
                       double half_y = 3000.0) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = length / 2.0;
    s.half_y_mm = half_y;
    s.half_z_mm = (top - bottom) / 2.0;
    s.center_x_mm = near_x + length / 2.0;
    s.center_y_mm = 0.0;
    s.center_z_mm = (top + bottom) / 2.0;
    return s;
}

std::vector<SurfaceContact> contactsOf(std::span<StructurePrimitive const> solids,
                                       Vec3<Length> const& feet, Capsule const& c) {
    return queryStructureContacts(solids, raised(feet, c.radiusMm()),
                                  raised(feet, c.heightMm() - c.radiusMm()), c.radiusMm());
}

// Feet at height `feet_z` placed so the bottom hemisphere overlaps the -x top edge of a box at
// (near_x, top) by `depth`; the hemisphere centre stays outside the box horizontally.
Vec3<Length> feetOverlappingEdge(Capsule const& c, double near_x, double top, double feet_z,
                                 double depth) {
    double const r = rMm(c);
    double const rise = (feet_z + r) - top;
    double const dx = std::sqrt((r - depth) * (r - depth) - rise * rise);
    return at(near_x - dx, 0.0, feet_z);
}

// The single contact of `c` at `feet` against `s`.
std::optional<SurfaceContact> onlyContact(StructurePrimitive const& s, Vec3<Length> const& feet,
                                          Capsule const& c) {
    std::vector<StructurePrimitive> const solids{s};
    std::vector<SurfaceContact> const cs = contactsOf(solids, feet, c);
    if (cs.size() != 1) return std::nullopt;
    return cs.front();
}

constexpr double k_depth_mm = 5.0;

// --- classifyLedgeContact ----------------------------------------------------------------------

TEST(ClassifyLedgeContactTest, ABoxEdgeOneMillimetreBelowTheStepHeightIsAStep) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const top = k_step_height_mm - 1.0;
        StructurePrimitive const s = box(0.0, 0.0, top);
        Vec3<Length> const feet = feetOverlappingEdge(c, 0.0, top, 0.0, k_depth_mm);
        std::optional<SurfaceContact> const contact = onlyContact(s, feet, c);
        ASSERT_TRUE(contact.has_value()) << static_cast<int>(t);
        EXPECT_EQ(LedgeContact::k_step, classifyLedgeContact(s, *contact, feet, c))
            << static_cast<int>(t);
        EXPECT_EQ(LedgeContact::k_step,
                  classifyLedgeContact(s, *contact, feet, c.radiusMm(), c.heightMm()))
            << static_cast<int>(t);
    }
}

TEST(ClassifyLedgeContactTest, ABoxEdgeOneMillimetreAboveTheStepHeightIsAWall) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const top = k_step_height_mm + 1.0;
        StructurePrimitive const s = box(0.0, 0.0, top);
        Vec3<Length> const feet = feetOverlappingEdge(c, 0.0, top, 0.0, k_depth_mm);
        std::optional<SurfaceContact> const contact = onlyContact(s, feet, c);
        ASSERT_TRUE(contact.has_value()) << static_cast<int>(t);
        EXPECT_EQ(LedgeContact::k_wall, classifyLedgeContact(s, *contact, feet, c))
            << static_cast<int>(t);
    }
}

TEST(ClassifyLedgeContactTest, TheStepBoundaryIsRelativeToTheFeetNotToTheWorld) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const feet_z = 2000.0;
        double const top = feet_z + k_step_height_mm - 1.0;
        StructurePrimitive const s = box(0.0, 0.0, top);
        Vec3<Length> const feet = feetOverlappingEdge(c, 0.0, top, feet_z, k_depth_mm);
        std::optional<SurfaceContact> const contact = onlyContact(s, feet, c);
        ASSERT_TRUE(contact.has_value()) << static_cast<int>(t);
        EXPECT_EQ(LedgeContact::k_step, classifyLedgeContact(s, *contact, feet, c))
            << static_cast<int>(t);
    }
}

TEST(ClassifyLedgeContactTest, ABoxSideMetByTheCylinderPartIsAFace) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const r = rMm(c);
        // Top above feet + radius but below the head: the side is met above the hemisphere.
        double const top = r + 200.0;
        ASSERT_LT(top, hMm(c));
        StructurePrimitive const s = box(0.0, 0.0, top);
        Vec3<Length> const feet = at(-(r - k_depth_mm), 0.0, 0.0);
        std::optional<SurfaceContact> const contact = onlyContact(s, feet, c);
        ASSERT_TRUE(contact.has_value()) << static_cast<int>(t);
        EXPECT_EQ(LedgeContact::k_face, classifyLedgeContact(s, *contact, feet, c))
            << static_cast<int>(t);
    }
}

// A wedge rising along +x by `deg`, its slope's mid point at the origin's column; the feet of a
// capsule whose hemisphere overlaps the slope there by `depth`.
struct WedgeSetup {
    StructurePrimitive solid;
    Vec3<double> normal;
    Vec3<Length> feet;
};

WedgeSetup wedgeUnder(Capsule const& c, double deg, double depth) {
    double const a = deg * std::numbers::pi / 180.0;
    WedgeSetup w;
    w.solid.kind = StructureKind::k_wedge;
    w.solid.half_x_mm = 5000.0;
    w.solid.half_y_mm = 5000.0;
    w.solid.half_z_mm = 5000.0 * std::tan(a);
    w.solid.center_z_mm = w.solid.half_z_mm;
    w.normal = Vec3<double>{-std::sin(a), 0.0, std::cos(a)};
    // The slope passes through (0, 0, center_z) (its mid point).
    double const r = rMm(c);
    double const cx = w.normal.x * (r - depth);
    double const cz = w.solid.center_z_mm + w.normal.z * (r - depth);
    w.feet = at(cx, 0.0, cz - r);
    return w;
}

TEST(ClassifyLedgeContactTest, AWedgeSlopeIsAFace) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const deg : {15.0, 30.0, 45.0}) {
            WedgeSetup const w = wedgeUnder(c, deg, k_depth_mm);
            std::optional<SurfaceContact> const contact = onlyContact(w.solid, w.feet, c);
            ASSERT_TRUE(contact.has_value()) << static_cast<int>(t) << " " << deg;
            EXPECT_EQ(LedgeContact::k_face, classifyLedgeContact(w.solid, *contact, w.feet, c))
                << static_cast<int>(t) << " " << deg;
        }
    }
}

TEST(ClassifyLedgeContactTest, ABoxTopMetFromStraightAboveIsAFace) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const top = 100.0;
        StructurePrimitive const s = box(-3000.0, 0.0, top);
        Vec3<Length> const feet = at(0.0, 0.0, top - k_depth_mm);
        std::optional<SurfaceContact> const contact = onlyContact(s, feet, c);
        ASSERT_TRUE(contact.has_value()) << static_cast<int>(t);
        EXPECT_EQ(LedgeContact::k_face, classifyLedgeContact(s, *contact, feet, c))
            << static_cast<int>(t);
    }
}

// A closed convex pipe lying along y on the ground, its top at `top`.
StructurePrimitive lyingPipe(double axis_x, double top) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.radius_mm = top / 2.0;
    s.thickness_mm = top / 2.0 - 5.0;
    s.arc_concave = false;
    s.sweep_start_rad = 0.0;
    s.sweep_rad = 2.0 * std::numbers::pi;
    s.length_mm = 6000.0;
    s.center_x_mm = axis_x;
    s.center_z_mm = top / 2.0;
    return s;
}

TEST(ClassifyLedgeContactTest, ALyingConvexPipeAsHighAsAStepBoxIsAFace) {
    double const top = k_step_height_mm - 1.0;
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const r = rMm(c);
        double const pr = top / 2.0;
        // Hemisphere centre (x, r), pipe axis (0, pr): centre distance r + pr - depth.
        double const reach = r + pr - k_depth_mm;
        double const rise = r - pr;
        StructurePrimitive const s = lyingPipe(0.0, top);
        Vec3<Length> const feet = at(-std::sqrt(reach * reach - rise * rise), 0.0, 0.0);
        std::optional<SurfaceContact> const contact = onlyContact(s, feet, c);
        ASSERT_TRUE(contact.has_value()) << static_cast<int>(t);
        EXPECT_EQ(LedgeContact::k_face, classifyLedgeContact(s, *contact, feet, c))
            << static_cast<int>(t);
    }
}

// --- ledgeAwareNormal --------------------------------------------------------------------------

TEST(LedgeAwareNormalTest, AStepContactReadsStraightUp) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const top = 100.0;
        StructurePrimitive const s = box(0.0, 0.0, top);
        Vec3<Length> const feet = feetOverlappingEdge(c, 0.0, top, 0.0, k_depth_mm);
        std::optional<SurfaceContact> const contact = onlyContact(s, feet, c);
        ASSERT_TRUE(contact.has_value());
        ASSERT_EQ(LedgeContact::k_step, classifyLedgeContact(s, *contact, feet, c));
        Vec3<double> const n = ledgeAwareNormal(s, *contact, feet, c.radiusMm(), c.heightMm());
        EXPECT_DOUBLE_EQ(0.0, n.x);
        EXPECT_DOUBLE_EQ(0.0, n.y);
        EXPECT_DOUBLE_EQ(1.0, n.z);
    }
}

TEST(LedgeAwareNormalTest, AWallContactIsTheUnitHorizontalPartOfItsNormal) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const top = 200.0;
        StructurePrimitive const s = box(0.0, 0.0, top);
        Vec3<Length> const feet = feetOverlappingEdge(c, 0.0, top, 0.0, k_depth_mm);
        std::optional<SurfaceContact> const contact = onlyContact(s, feet, c);
        ASSERT_TRUE(contact.has_value());
        ASSERT_EQ(LedgeContact::k_wall, classifyLedgeContact(s, *contact, feet, c));
        Vec3<double> const n = ledgeAwareNormal(s, *contact, feet, c.radiusMm(), c.heightMm());
        EXPECT_EQ(0.0, n.z);
        EXPECT_NEAR(1.0, std::hypot(n.x, n.y), 1e-12);
        // Same horizontal direction as the contact's normal.
        double const h = std::hypot(contact->normal.x, contact->normal.y);
        EXPECT_NEAR(contact->normal.x / h, n.x, 1e-12);
        EXPECT_NEAR(contact->normal.y / h, n.y, 1e-12);
    }
}

TEST(LedgeAwareNormalTest, AFaceContactKeepsItsOwnNormal) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        WedgeSetup const w = wedgeUnder(c, 30.0, k_depth_mm);
        std::optional<SurfaceContact> const contact = onlyContact(w.solid, w.feet, c);
        ASSERT_TRUE(contact.has_value());
        ASSERT_EQ(LedgeContact::k_face, classifyLedgeContact(w.solid, *contact, w.feet, c));
        Vec3<double> const n =
            ledgeAwareNormal(w.solid, *contact, w.feet, c.radiusMm(), c.heightMm());
        EXPECT_EQ(contact->normal.x, n.x);
        EXPECT_EQ(contact->normal.y, n.y);
        EXPECT_EQ(contact->normal.z, n.z);
    }
}

// --- horizontalUnit ----------------------------------------------------------------------------

TEST(HorizontalUnitTest, IsTheUnitPlanDirectionOfTheNormal) {
    for (double const turn : {0.0, 40.0, 135.0, 260.0}) {
        double const a = turn * std::numbers::pi / 180.0;
        for (double const flat : {1e-3, 0.6, 1.0}) {
            for (double const side : {-1.0, 1.0}) {
                double const nz = side * std::sqrt(1.0 - flat * flat);
                Vec3<double> const out =
                    horizontalUnit(Vec3<double>{flat * std::cos(a), flat * std::sin(a), nz});
                EXPECT_NEAR(std::cos(a), out.x, 1e-12) << turn << " " << flat;
                EXPECT_NEAR(std::sin(a), out.y, 1e-12) << turn << " " << flat;
                EXPECT_EQ(0.0, out.z);
            }
        }
    }
}

// --- capsuleContacts ---------------------------------------------------------------------------

TEST(CapsuleContactsTest, AreQueryStructureContactsOfTheCapsuleOnItsFeet) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const r = rMm(c);
        // A floor, a wall, a ceiling the head is in, and one out of reach.
        std::vector<StructurePrimitive> const solids{
            box(-3000.0, -500.0, 2.0), box(r - 4.0, -500.0, 5000.0),
            box(-3000.0, hMm(c) - 3.0, hMm(c) + 500.0), box(r + 500.0, -500.0, 5000.0)};
        Vec3<Length> const feet = at(0.0, 0.0, 0.0);
        std::vector<SurfaceContact> const got = capsuleContacts(solids, feet, c);
        std::vector<SurfaceContact> const want = contactsOf(solids, feet, c);
        ASSERT_EQ(want.size(), 3u) << "setup";
        ASSERT_EQ(got.size(), want.size());
        for (std::size_t i = 0; i < got.size(); ++i) {
            EXPECT_EQ(got[i].solid_index, want[i].solid_index);
            EXPECT_NEAR(magnitude(got[i].normal - want[i].normal), 0.0, 1e-9);
            EXPECT_QUANTITY_NEAR(want[i].penetration, got[i].penetration, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(want[i].point.x, got[i].point.x, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(want[i].point.y, got[i].point.y, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(want[i].point.z, got[i].point.z, 1e-6 * mm);
        }
        EXPECT_FALSE(capsuleClearOf(solids, feet, c));
        EXPECT_TRUE(capsuleContacts(solids, at(0.0, 0.0, 9000.0), c).empty());
        EXPECT_TRUE(capsuleClearOf(solids, at(0.0, 0.0, 9000.0), c));
    }
}

// --- capsuleClearOf ----------------------------------------------------------------------------

Capsule medium() { return suitCapsule(suit::SuitType::k_medium); }

TEST(CapsuleClearOfTest, AnEmptySpanIsAlwaysClear) {
    EXPECT_TRUE(capsuleClearOf({}, at(0.0, 0.0, 0.0), medium()));
}

TEST(CapsuleClearOfTest, ACapsuleStandingBesideABoxIsClear) {
    Capsule const c = medium();
    std::vector<StructurePrimitive> const solids{box(rMm(c) + 10.0, 0.0, 3000.0)};
    EXPECT_TRUE(capsuleClearOf(solids, at(0.0, 0.0, 0.0), c));
}

TEST(CapsuleClearOfTest, ACapsuleOverlappingABoxIsNotClear) {
    Capsule const c = medium();
    std::vector<StructurePrimitive> const solids{box(rMm(c) - 10.0, 0.0, 3000.0)};
    EXPECT_FALSE(capsuleClearOf(solids, at(0.0, 0.0, 0.0), c));
}

// --- stepLift ----------------------------------------------------------------------------------

constexpr auto k_probe = 0.01 * mm;
constexpr double k_low_top_mm = 100.0;

TEST(StepLiftTest, AClearCapsuleIsLiftedByNothing) {
    Capsule const c = medium();
    std::vector<StructurePrimitive> const solids{box(rMm(c) + 10.0, 0.0, k_low_top_mm)};
    std::optional<Length> const lift =
        stepLift(solids, at(0.0, 0.0, 0.0), c, k_step_height_mm * mm);
    ASSERT_TRUE(lift.has_value());
    EXPECT_QUANTITY_EQ(0.0 * mm, *lift);
}

TEST(StepLiftTest, ACapsuleOnALowEdgeIsLiftedByTheLeastClearingLift) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        std::vector<StructurePrimitive> const solids{box(0.0, 0.0, k_low_top_mm)};
        Vec3<Length> const feet = feetOverlappingEdge(c, 0.0, k_low_top_mm, 0.0, k_depth_mm);
        ASSERT_FALSE(capsuleClearOf(solids, feet, c));
        Length const max_lift = k_step_height_mm * mm;
        std::optional<Length> const lift = stepLift(solids, feet, c, max_lift);
        ASSERT_TRUE(lift.has_value()) << static_cast<int>(t);
        EXPECT_GT(*lift, 0.0 * mm);
        EXPECT_LE(*lift, max_lift);
        EXPECT_TRUE(capsuleClearOf(solids, raised(feet, *lift), c)) << static_cast<int>(t);
        EXPECT_FALSE(capsuleClearOf(solids, raised(feet, *lift - k_probe), c))
            << static_cast<int>(t);
    }
}

TEST(StepLiftTest, ACeilingLeavingTooLittleHeadroomGivesNoLift) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        // Hemisphere centre right over the edge: clearing it needs a lift of the full top height;
        // a ceiling half that far above the head leaves too little room.
        Vec3<Length> const feet = at(0.0, 0.0, 0.0);
        double const ceiling = hMm(c) + k_low_top_mm / 2.0;
        std::vector<StructurePrimitive> const solids{box(0.0, 0.0, k_low_top_mm),
                                                     box(-3000.0, ceiling, ceiling + 1000.0)};
        ASSERT_FALSE(capsuleClearOf(solids, feet, c));
        EXPECT_FALSE(stepLift(solids, feet, c, k_step_height_mm * mm).has_value())
            << static_cast<int>(t);
    }
}

TEST(StepLiftTest, AZeroMaxLiftOnAnOverlappingPoseGivesNoLift) {
    Capsule const c = medium();
    std::vector<StructurePrimitive> const solids{box(0.0, 0.0, k_low_top_mm)};
    Vec3<Length> const feet = feetOverlappingEdge(c, 0.0, k_low_top_mm, 0.0, k_depth_mm);
    ASSERT_FALSE(capsuleClearOf(solids, feet, c));
    EXPECT_FALSE(stepLift(solids, feet, c, 0.0 * mm).has_value());
}

// --- uprightBody -------------------------------------------------------------------------------

TEST(UprightBodyTest, IsTheCapsulesAxisAndRadiusFromTheFeetUp) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        MovingBody const b = uprightBody(at(10.0, -20.0, 30.0), c, at(1.0, 2.0, 3.0));
        EXPECT_DOUBLE_EQ(b.radius_mm, rMm(c));
        EXPECT_DOUBLE_EQ(b.axis_mm, hMm(c) - 2.0 * rMm(c));
        EXPECT_NEAR(magnitude(b.bottom_mm - Vec3<double>{10.0, -20.0, 30.0 + rMm(c)}), 0.0, 1e-9);
        EXPECT_NEAR(magnitude(b.motion_mm - Vec3<double>{1.0, 2.0, 3.0}), 0.0, 1e-9);
    }
}

// --- stepRise ----------------------------------------------------------------------------------

TEST(StepRiseHeightTest, IsTheHeightOfAnEdgesTopAboveTheFeet) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const feet_z : {0.0, 2000.0}) {
            for (double const rise : {10.0, 100.0, k_step_height_mm - 1.0}) {
                StructurePrimitive const s = box(0.0, -1000.0, feet_z + rise);
                Vec3<Length> const feet = feetOverlappingEdge(c, 0.0, feet_z + rise, feet_z, 1.0);
                std::optional<SurfaceContact> const contact = onlyContact(s, feet, c);
                ASSERT_TRUE(contact.has_value());
                ASSERT_EQ(LedgeContact::k_step, classifyLedgeContact(s, *contact, feet, c));
                EXPECT_QUANTITY_NEAR(rise * mm, stepRise(s, *contact, feet, c), k_probe)
                    << static_cast<int>(t);
            }
        }
    }
}

TEST(StepRiseHeightTest, AContactBelowTheTopReadsTheTopNotTheContact) {
    double const top = 120.0;
    StructurePrimitive const s = box(0.0, -1000.0, top);
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        Vec3<Length> const feet = feetOverlappingEdge(c, 0.0, top, 0.0, 1.0);
        for (double const z : {20.0, 60.0, 110.0}) {
            // On the box's side; classifyLedgeContact takes any contact on the surface.
            SurfaceContact const side{.normal = {-1.0, 0.0, 0.0}, .point = at(0.0, 0.0, z)};
            ASSERT_EQ(LedgeContact::k_step, classifyLedgeContact(s, side, feet, c)) << z;
            EXPECT_QUANTITY_NEAR(top * mm, stepRise(s, side, feet, c), k_probe) << z;
        }
    }
}

// --- verticalWay -------------------------------------------------------------------------------

constexpr double k_way_mm = 100.0;

TEST(VerticalWayTest, WithNothingInTheWayItIsTheWholeHeight) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (std::vector<StructurePrimitive> const& solids :
             {std::vector<StructurePrimitive>{}, {box(rMm(c) + 500.0, -5000.0, 5000.0)}}) {
            for (double const height : {k_way_mm, -k_way_mm}) {
                EXPECT_QUANTITY_NEAR(
                    height * mm, verticalWay(solids, at(0.0, 0.0, 0.0), c, height * mm), k_probe);
            }
        }
    }
}

TEST(VerticalWayTest, ItEndsAtTheFirstSolidAboveOrBelow) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const gap : {10.0, 60.0}) {
            std::vector<StructurePrimitive> const ceiling{
                box(-3000.0, hMm(c) + gap, hMm(c) + gap + 20.0)};
            EXPECT_QUANTITY_NEAR(
                gap * mm, verticalWay(ceiling, at(0.0, 0.0, 0.0), c, k_way_mm * mm), k_probe);
            std::vector<StructurePrimitive> const floor{box(-3000.0, -gap - 20.0, -gap)};
            EXPECT_QUANTITY_NEAR(-gap * mm,
                                 verticalWay(floor, at(0.0, 0.0, 0.0), c, -k_way_mm * mm), k_probe);
        }
    }
}

TEST(VerticalWayTest, ATouchedSolidStopsOnlyTheMoveIntoIt) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        Vec3<Length> const feet = at(0.0, 0.0, 0.0);
        std::vector<StructurePrimitive> const ceiling{box(-3000.0, hMm(c), hMm(c) + 500.0)};
        EXPECT_QUANTITY_EQ(0.0 * mm, verticalWay(ceiling, feet, c, k_way_mm * mm));
        EXPECT_QUANTITY_NEAR(-k_way_mm * mm, verticalWay(ceiling, feet, c, -k_way_mm * mm),
                             k_probe);
        std::vector<StructurePrimitive> const floor{box(-3000.0, -500.0, 0.0)};
        EXPECT_QUANTITY_EQ(0.0 * mm, verticalWay(floor, feet, c, -k_way_mm * mm));
        EXPECT_QUANTITY_NEAR(k_way_mm * mm, verticalWay(floor, feet, c, k_way_mm * mm), k_probe);
        std::vector<StructurePrimitive> const wall{box(rMm(c), -5000.0, 5000.0)};
        EXPECT_QUANTITY_NEAR(k_way_mm * mm, verticalWay(wall, feet, c, k_way_mm * mm), k_probe);
        EXPECT_QUANTITY_NEAR(-k_way_mm * mm, verticalWay(wall, feet, c, -k_way_mm * mm), k_probe);
    }
}

// --- wallSeparation ----------------------------------------------------------------------------

Vec3<double> const k_minus_x{-1.0, 0.0, 0.0};

TEST(WallSeparationTest, AClearPoseNeedsNoShift) {
    Capsule const c = medium();
    StructurePrimitive const s = box(rMm(c) + 10.0, 0.0, 3000.0);
    EXPECT_QUANTITY_EQ(0.0 * mm, wallSeparation(s, at(0.0, 0.0, 0.0), c, k_minus_x));
}

TEST(WallSeparationTest, AnOverlappingPoseIsShiftedByTheLeastClearingShift) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        StructurePrimitive const s = box(rMm(c) - 50.0, 0.0, 3000.0);
        std::vector<StructurePrimitive> const solids{s};
        Vec3<Length> const feet = at(0.0, 0.0, 0.0);
        ASSERT_FALSE(capsuleClearOf(solids, feet, c));
        Length const shift = wallSeparation(s, feet, c, k_minus_x);
        EXPECT_GT(shift, 0.0 * mm);
        EXPECT_LT(shift, 2.0 * c.radiusMm());
        Vec3<Length> const out{feet.x - shift, feet.y, feet.z};
        Vec3<Length> const short_of{feet.x - shift + k_probe, feet.y, feet.z};
        EXPECT_TRUE(capsuleClearOf(solids, out, c)) << static_cast<int>(t);
        EXPECT_FALSE(capsuleClearOf(solids, short_of, c)) << static_cast<int>(t);
    }
}

TEST(WallSeparationTest, APoseStillOverlappingAtTwiceTheRadiusIsShiftedByTwiceTheRadius) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        StructurePrimitive const s = box(-5000.0, -1000.0, 5000.0, 10000.0);
        EXPECT_QUANTITY_EQ(2.0 * c.radiusMm(), wallSeparation(s, at(0.0, 0.0, 0.0), c, k_minus_x))
            << static_cast<int>(t);
    }
}

// --- resolveBodyContacts -----------------------------------------------------------------------

constexpr KilogramF64 k_mass = 100.0 * kg;

TickPoint now() { return tickFromNanos(10'000'000); }

Vec3<Speed> ms(double x, double y, double z) {
    return Vec3<Speed>{x * m / s, y * m / s, z * m / s};
}

BodyContacts resolve(GameMap const& map, Capsule const& c, Vec3<Length> const& feet,
                     Vec3<Speed> const& v, std::span<StructurePrimitive const> solids) {
    std::optional<FaceId> const face =
        classifyVolumeContact(map, FootprintDisc{feet.x.in(mm), feet.y.in(mm), c.radiusMm()},
                              feet.z.in(mm))
            .face;
    return resolveBodyContacts(feet, v, c, k_mass, face, now(), map, freeHeading(), solids, {});
}

// Feet `gap` mm (horizontally) short of the hemisphere touching the -x top edge at (near_x, top).
Vec3<Length> feetShortOfEdge(Capsule const& c, double near_x, double top, double feet_z,
                             double gap) {
    double const r = rMm(c);
    double const rise = (feet_z + r) - top;
    return at(near_x - std::sqrt(r * r - rise * rise) - gap, 0.0, feet_z);
}

TEST(ResolveBodyContactsStepTest, AStepNeverRaisesVerticalSpeedOrTouchesHorizontalSpeed) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        std::vector<StructurePrimitive> const solids{box(1000.0, 0.0, k_low_top_mm)};
        Vec3<Length> const start = feetShortOfEdge(c, 1000.0, k_low_top_mm, 0.0, 1.0);
        for (double const vz : {0.0, 1.0}) {
            Vec3<Speed> const v = ms(8.3, 1.0, vz);
            BodyContacts const r = resolve(map, c, start, v, solids);
            ASSERT_GT(r.feet.z, start.z + v.z * k_physics_tick)
                << "setup: the body must be lifted onto the step " << static_cast<int>(t);
            EXPECT_LE(r.velocity.z, v.z) << static_cast<int>(t) << " vz " << vz;
            EXPECT_QUANTITY_EQ(v.x, r.velocity.x);
            EXPECT_QUANTITY_EQ(v.y, r.velocity.y);
        }
    }
}

TEST(ResolveBodyContactsStepTest, AFallingBodyStepsOntoALedgeAndPaysItsDownwardClosingSpeed) {
    GameMap const map = flatFloor();
    double const top = 2000.0;
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        std::vector<StructurePrimitive> const solids{box(1000.0, 0.0, top)};
        Vec3<Length> const start = feetShortOfEdge(c, 1000.0, top, top - 50.0, 1.0);
        Vec3<Speed> const v = ms(4.0, 0.0, -1.0);
        BodyContacts const r = resolve(map, c, start, v, solids);
        ASSERT_GT(r.feet.z, start.z + v.z * k_physics_tick)
            << "setup: the body must be lifted onto the step " << static_cast<int>(t);
        EXPECT_QUANTITY_NEAR(1.0 * m / s, r.removed_normal_speed, 1e-9 * m / s)
            << static_cast<int>(t);
        EXPECT_GE(r.velocity.z, 0.0 * m / s);
        EXPECT_QUANTITY_EQ(v.x, r.velocity.x);
        EXPECT_QUANTITY_EQ(v.y, r.velocity.y);
    }
}

TEST(ResolveBodyContactsStepTest, AWallEdgeAddsNoVerticalSpeed) {
    GameMap const map = flatFloor();
    double const feet_z = 1000.0;
    double const top = feet_z + 200.0;
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        std::vector<StructurePrimitive> const solids{box(1000.0, 0.0, top)};
        Vec3<Length> const start = feetShortOfEdge(c, 1000.0, top, feet_z, 1.0);
        Vec3<Speed> const v = ms(8.3, 0.0, -1.0);
        BodyContacts const r = resolve(map, c, start, v, solids);
        ASSERT_GT(r.removed_normal_speed, 0.0 * m / s) << "setup: must hit the edge";
        EXPECT_QUANTITY_EQ(v.z, r.velocity.z) << static_cast<int>(t);
        EXPECT_LT(r.velocity.x, v.x);
        EXPECT_LE(r.feet.z, start.z) << static_cast<int>(t);
    }
}

TEST(ResolveBodyContactsStepTest, NoSolidsInReachEqualsAnEmptySpan) {
    GameMap const map = flatFloor();
    Capsule const c = medium();
    std::vector<StructurePrimitive> const far{box(5000.0, 0.0, k_low_top_mm, 1000.0, 500.0)};
    for (Vec3<Speed> const v : {ms(8.3, 1.0, 0.0), ms(3.0, 0.0, -5.0)}) {
        Vec3<Length> const start = at(0.0, 0.0, 20.0);
        BodyContacts const empty = resolve(map, c, start, v, {});
        BodyContacts const with_far = resolve(map, c, start, v, far);
        EXPECT_QUANTITY_EQ(empty.feet.x, with_far.feet.x);
        EXPECT_QUANTITY_EQ(empty.feet.y, with_far.feet.y);
        EXPECT_QUANTITY_EQ(empty.feet.z, with_far.feet.z);
        EXPECT_QUANTITY_EQ(empty.velocity.x, with_far.velocity.x);
        EXPECT_QUANTITY_EQ(empty.velocity.y, with_far.velocity.y);
        EXPECT_QUANTITY_EQ(empty.velocity.z, with_far.velocity.z);
        EXPECT_QUANTITY_EQ(empty.removed_normal_speed, with_far.removed_normal_speed);
        EXPECT_EQ(empty.impact_demand, with_far.impact_demand);
    }
}

TEST(ResolveBodyContactsStepTest, AWedgeSlopeKeepsTheContactRuleAlongItsNormal) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const deg : {15.0, 30.0, 45.0}) {
            // Hemisphere 1 mm off the slope, closing on it this tick.
            WedgeSetup const w = wedgeUnder(c, deg, -1.0);
            std::vector<StructurePrimitive> const solids{w.solid};
            Vec3<Speed> const v = ms(8.0, 0.0, -2.0);
            BodyContacts const r = resolve(map, c, w.feet, v, solids);
            ASSERT_GT(r.removed_normal_speed, 0.0 * m / s) << "setup: must hit the slope";
            Vec3<Speed> const expected =
                resolveContactVelocity(v, w.normal, k_impact_bounce_fraction);
            EXPECT_QUANTITY_NEAR(expected.x, r.velocity.x, 1e-6 * m / s)
                << static_cast<int>(t) << " " << deg;
            EXPECT_QUANTITY_NEAR(expected.y, r.velocity.y, 1e-6 * m / s);
            EXPECT_QUANTITY_NEAR(expected.z, r.velocity.z, 1e-6 * m / s)
                << static_cast<int>(t) << " " << deg;
        }
    }
}

// --- BodyContacts::step_lift -------------------------------------------------------------------

TEST(ResolveBodyContactsStepLiftTest, IsZeroWithNoSolids) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_suits) {
        for (Vec3<Speed> const v : {ms(8.3, 1.0, 0.0), ms(3.0, 0.0, -5.0)}) {
            BodyContacts const r = resolve(map, suitCapsule(t), at(0.0, 0.0, 20.0), v, {});
            EXPECT_QUANTITY_EQ(0.0 * mm, r.step_lift) << static_cast<int>(t);
        }
    }
}

TEST(ResolveBodyContactsStepLiftTest, IsZeroOnAWallEdge) {
    GameMap const map = flatFloor();
    double const feet_z = 1000.0;
    double const top = feet_z + 200.0;
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        std::vector<StructurePrimitive> const solids{box(1000.0, 0.0, top)};
        Vec3<Length> const start = feetShortOfEdge(c, 1000.0, top, feet_z, 1.0);
        BodyContacts const r = resolve(map, c, start, ms(8.3, 0.0, -1.0), solids);
        ASSERT_GT(r.removed_normal_speed, 0.0 * m / s) << "setup: must hit the edge";
        EXPECT_QUANTITY_EQ(0.0 * mm, r.step_lift) << static_cast<int>(t);
    }
}

TEST(ResolveBodyContactsStepLiftTest, IsZeroOnAWedgeSlope) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const deg : {15.0, 30.0, 45.0}) {
            WedgeSetup const w = wedgeUnder(c, deg, -1.0);
            std::vector<StructurePrimitive> const solids{w.solid};
            BodyContacts const r = resolve(map, c, w.feet, ms(8.0, 0.0, -2.0), solids);
            ASSERT_GT(r.removed_normal_speed, 0.0 * m / s) << "setup: must hit the slope";
            EXPECT_QUANTITY_EQ(0.0 * mm, r.step_lift) << static_cast<int>(t) << " " << deg;
        }
    }
}

TEST(ResolveBodyContactsStepLiftTest, OnAStepEdgeIsPositiveAndAtMostTheStepHeightPlusTheTicksDip) {
    GameMap const map = flatFloor();
    for (double const top : {k_low_top_mm, k_step_height_mm - 1.0}) {
        for (suit::SuitType const t : k_suits) {
            Capsule const c = suitCapsule(t);
            std::vector<StructurePrimitive> const solids{box(1000.0, 0.0, top)};
            Vec3<Length> const start = feetShortOfEdge(c, 1000.0, top, 0.0, 1.0);
            for (double const vz : {0.0, -1.0}) {
                Vec3<Speed> const v = ms(8.3, 0.0, vz);
                BodyContacts const r = resolve(map, c, start, v, solids);
                Length const dip = -(v.z * k_physics_tick);
                EXPECT_GT(r.step_lift, 0.0 * mm) << static_cast<int>(t) << " " << top << " " << vz;
                EXPECT_LE(r.step_lift, k_step_height_mm * mm + dip)
                    << static_cast<int>(t) << " " << top << " " << vz;
            }
        }
    }
}

TEST(ResolveBodyContactsStepLiftTest, EqualsTheHeightGainedFromTheStepWhenNothingElseMovesZ) {
    GameMap const map = flatFloor();
    for (double const top : {k_low_top_mm, k_step_height_mm - 1.0}) {
        for (suit::SuitType const t : k_suits) {
            Capsule const c = suitCapsule(t);
            std::vector<StructurePrimitive> const solids{box(1000.0, 0.0, top)};
            // A level run along the floor: no vertical speed, so only the step changes z.
            Vec3<Length> const start = feetShortOfEdge(c, 1000.0, top, 0.0, 1.0);
            BodyContacts const r = resolve(map, c, start, ms(8.3, 0.0, 0.0), solids);
            ASSERT_GT(r.feet.z, start.z) << "setup: the body must be lifted onto the step";
            EXPECT_QUANTITY_NEAR(r.feet.z - start.z, r.step_lift, 1e-6 * mm)
                << static_cast<int>(t) << " " << top;
        }
    }
}

// --- classifyStructureSupport ------------------------------------------------------------------

StructureSupport supportAt(std::span<StructurePrimitive const> solids, Vec3<Length> const& feet,
                           Capsule const& c) {
    return classifyStructureSupport(solids, raised(feet, c.radiusMm()),
                                    raised(feet, c.heightMm() - c.radiusMm()), c.radiusMm());
}

TEST(ClassifyStructureSupportStepTest, ACapsulePerchedOnAStepEdgeIsSupportedStraightUp) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const r = rMm(c);
        std::vector<StructurePrimitive> const solids{box(0.0, 0.0, k_low_top_mm)};
        // Hemisphere centre 50 mm outside the edge, resting on it 1 mm deep: the contact is the
        // edge, and its top is a little above the feet.
        double const centre_z = k_low_top_mm + std::sqrt((r - 1.0) * (r - 1.0) - 50.0 * 50.0);
        Vec3<Length> const feet = at(-50.0, 0.0, centre_z - r);
        ASSERT_LT(feet.z, k_low_top_mm * mm);
        StructureSupport const sup = supportAt(solids, feet, c);
        EXPECT_TRUE(sup.supported) << static_cast<int>(t);
        EXPECT_DOUBLE_EQ(0.0, sup.normal.x);
        EXPECT_DOUBLE_EQ(0.0, sup.normal.y);
        EXPECT_DOUBLE_EQ(1.0, sup.normal.z);
    }
}

TEST(ClassifyStructureSupportStepTest, ACapsuleTouchingAWallEdgeIsNotSupported) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const top = 200.0;
        std::vector<StructurePrimitive> const solids{box(0.0, 0.0, top)};
        Vec3<Length> const feet = feetOverlappingEdge(c, 0.0, top, 0.0, 1.0);
        EXPECT_FALSE(supportAt(solids, feet, c).supported) << static_cast<int>(t);
    }
}

// --- skiSurfaceWithin --------------------------------------------------------------------------

// Terrain far below, so a structure is the only ski surface in reach.
GameMap deepFloor() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return -20000.0; }));
    buildRegionIndex(&map);
    return map;
}

TEST(SkiSurfaceWithinStepTest, NearAStepEdgeTheStructureNormalIsStraightUp) {
    GameMap const map = deepFloor();
    Vec3<double> const up{0.0, 0.0, 1.0};
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        std::vector<StructurePrimitive> const solids{box(0.0, -1000.0, k_low_top_mm)};
        Vec3<Length> const feet = feetShortOfEdge(c, 0.0, k_low_top_mm, 0.0, 20.0);
        ASSERT_TRUE(capsuleClearOf(solids, feet, c));
        SkiSurface const sk = skiSurfaceWithin(map, solids, feet, c, up, 500.0 * mm);
        ASSERT_TRUE(sk.found) << static_cast<int>(t);
        EXPECT_EQ(SkiSurfaceKind::k_structure, sk.kind);
        EXPECT_DOUBLE_EQ(0.0, sk.normal.x) << static_cast<int>(t);
        EXPECT_DOUBLE_EQ(0.0, sk.normal.y);
        EXPECT_DOUBLE_EQ(1.0, sk.normal.z) << static_cast<int>(t);
    }
}

}  // namespace
}  // namespace unbound
