#include "src/unbound/render/course_prop.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/render/renderer_api.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// render/course_prop.hpp's contract: a booth prop's envelope turns about +z once per period,
// starting along +x, at the prop's centre, k_course_prop_scale times the held size.
namespace unbound::render {
namespace {

CourseProp pistolProp() {
    CourseProp prop;
    prop.center_mm = Vec3d{1000.0, -2000.0, 3500.0};
    prop.weapon = weapon::WeaponType::k_pistol;
    return prop;
}

void expectDir(Vec3<double> const& v, double x, double y, double z, char const* what) {
    EXPECT_NEAR(v.x, x, 1e-6) << what;
    EXPECT_NEAR(v.y, y, 1e-6) << what;
    EXPECT_NEAR(v.z, z, 1e-6) << what;
}

double dot(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

TEST(CoursePropEnvelopeTest, AtTimeZeroForwardIsPlusXAndUpIsPlusZ) {
    WeaponBoxPose const pose = coursePropEnvelope(pistolProp(), 0);
    expectDir(pose.forward, 1.0, 0.0, 0.0, "forward");
    expectDir(pose.up, 0.0, 0.0, 1.0, "up");
}

TEST(CoursePropEnvelopeTest, AtAQuarterPeriodForwardIsPlusY) {
    WeaponBoxPose const pose = coursePropEnvelope(pistolProp(), k_course_prop_period_ns / 4);
    expectDir(pose.forward, 0.0, 1.0, 0.0, "forward");
    expectDir(pose.up, 0.0, 0.0, 1.0, "up");
}

TEST(CoursePropEnvelopeTest, AfterOnePeriodForwardIsPlusXAgain) {
    WeaponBoxPose const pose = coursePropEnvelope(pistolProp(), k_course_prop_period_ns);
    expectDir(pose.forward, 1.0, 0.0, 0.0, "forward");
}

TEST(CoursePropEnvelopeTest, RightIsAUnitVectorPerpendicularToForwardAndUp) {
    for (std::int64_t const t : {std::int64_t{0}, k_course_prop_period_ns / 7,
                                 k_course_prop_period_ns / 3, 5 * k_course_prop_period_ns / 4}) {
        WeaponBoxPose const pose = coursePropEnvelope(pistolProp(), t);
        EXPECT_NEAR(dot(pose.right, pose.forward), 0.0, 1e-9) << t;
        EXPECT_NEAR(dot(pose.right, pose.up), 0.0, 1e-9) << t;
        EXPECT_NEAR(dot(pose.right, pose.right), 1.0, 1e-6) << t;
    }
}

TEST(CoursePropEnvelopeTest, CentreIsThePropsCentre) {
    CourseProp const prop = pistolProp();
    WeaponBoxPose const pose = coursePropEnvelope(prop, k_course_prop_period_ns / 3);
    EXPECT_QUANTITY_NEAR(prop.center_mm.x * mm, pose.center.x, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(prop.center_mm.y * mm, pose.center.y, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(prop.center_mm.z * mm, pose.center.z, 1e-6 * mm);
}

TEST(CoursePropEnvelopeTest, HalfExtentsAreTheWeaponsHeldOnesTimesTheScale) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_mortar}) {
        CourseProp prop = pistolProp();
        prop.weapon = w;
        Vec3<Length> const held = weaponFrameVec(weaponBoxHalfExtents(w));
        WeaponBoxPose const pose = coursePropEnvelope(prop, 0);
        EXPECT_QUANTITY_NEAR(held.x * k_course_prop_scale, pose.half_extents.x, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(held.y * k_course_prop_scale, pose.half_extents.y, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(held.z * k_course_prop_scale, pose.half_extents.z, 1e-6 * mm);
    }
}

}  // namespace
}  // namespace unbound::render
