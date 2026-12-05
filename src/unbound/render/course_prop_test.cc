/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/course_prop.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "src/unbound/render/renderer_api.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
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
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_mortar, weapon::WeaponType::k_grapple,
          weapon::WeaponType::k_railgun, weapon::WeaponType::k_sword}) {
        CourseProp prop = pistolProp();
        prop.weapon = w;
        Vec3<Length> const held = detail::heldGunHalfExtents(w);
        WeaponBoxPose const pose = coursePropEnvelope(prop, 0);
        EXPECT_QUANTITY_NEAR(held.x * k_course_prop_scale, pose.half_extents.x, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(held.y * k_course_prop_scale, pose.half_extents.y, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(held.z * k_course_prop_scale, pose.half_extents.z, 1e-6 * mm);
    }
}

using W = weapon::WeaponType;

CourseProp weaponProp(W w) {
    CourseProp prop = pistolProp();
    prop.weapon = w;
    return prop;
}

TEST(CoursePropFigureTest, ASuitPropIsASuitFigure) {
    CourseProp prop = pistolProp();
    prop.weapon = W::k_none;
    prop.suit = suit::SuitType::k_medium;
    EXPECT_EQ(coursePropFigure(prop), CoursePropFigure::k_suit);
}

TEST(CoursePropFigureTest, NoWeaponIsNoFigure) {
    EXPECT_EQ(coursePropFigure(weaponProp(W::k_none)), CoursePropFigure::k_none);
}

TEST(CoursePropFigureTest, ThrowablesFollowTheirBehaviour) {
    EXPECT_EQ(coursePropFigure(weaponProp(W::k_grenade_impact_shock)), CoursePropFigure::k_grenade);
    EXPECT_EQ(coursePropFigure(weaponProp(W::k_grenade_bouncy_explosive)),
              CoursePropFigure::k_grenade);
    EXPECT_EQ(coursePropFigure(weaponProp(W::k_grenade_sticky_rubber)),
              CoursePropFigure::k_grenade);
    EXPECT_EQ(coursePropFigure(weaponProp(W::k_mine_impulse)), CoursePropFigure::k_hover_mine);
    EXPECT_EQ(coursePropFigure(weaponProp(W::k_ground_mine_shock)), CoursePropFigure::k_placed);
}

TEST(CoursePropFigureTest, TheTurretsArePlacedFigures) {
    EXPECT_EQ(coursePropFigure(weaponProp(W::k_protector)), CoursePropFigure::k_placed);
    EXPECT_EQ(coursePropFigure(weaponProp(W::k_marker)), CoursePropFigure::k_placed);
}

TEST(CoursePropFigureTest, GunsMeleeRailgunAndGrappleAreGunFigures) {
    for (W const w : {W::k_pistol, W::k_chaingun_s, W::k_mortar, W::k_sword, W::k_shock_baton,
                      W::k_railgun, W::k_grapple}) {
        EXPECT_EQ(coursePropFigure(weaponProp(w)), CoursePropFigure::k_gun) << weapon::name(w);
    }
}

TEST(CoursePropFigureTest, EveryBoothWeaponHasAFigureAndEveryGunADrawableEnvelope) {
    for (std::size_t i = 0; i < toUnderlying(W::k_count); ++i) {
        auto const w = static_cast<W>(i);
        if (w == W::k_none || w == W::k_flag_throw) continue;
        CoursePropFigure const fig = coursePropFigure(weaponProp(w));
        EXPECT_NE(fig, CoursePropFigure::k_none) << weapon::name(w);
        if (fig != CoursePropFigure::k_gun) continue;
        Vec3<Length> const held = detail::heldGunHalfExtents(w);
        EXPECT_GT(held.x, 0.0 * mm) << weapon::name(w);
        EXPECT_GT(held.y, 0.0 * mm) << weapon::name(w);
        EXPECT_GT(held.z, 0.0 * mm) << weapon::name(w);
    }
}

CourseProp outlinedProp(double hx, double hy) {
    CourseProp prop = pistolProp();
    prop.outline_half_x_mm = hx;
    prop.outline_half_y_mm = hy;
    prop.floor_z_mm = 2000.0;
    return prop;
}

TEST(CoursePropOutlineTest, NoOutlineWithoutBothHalfExtents) {
    EXPECT_TRUE(coursePropOutline(outlinedProp(0.0, 0.0)).empty());
    EXPECT_TRUE(coursePropOutline(outlinedProp(1000.0, 0.0)).empty());
    EXPECT_TRUE(coursePropOutline(outlinedProp(0.0, 1000.0)).empty());
}

TEST(CoursePropOutlineTest, FourBarsInsideTheRectangleWithOuterFacesOnIt) {
    for (auto const [hx, hy] : {std::pair{1500.0, 1500.0}, std::pair{2500.0, 1000.0}}) {
        CourseProp const prop = outlinedProp(hx, hy);
        std::vector<CourseOutlineBar> const bars = coursePropOutline(prop);
        ASSERT_EQ(bars.size(), 4U);
        double const x0 = prop.center_mm.x - hx;
        double const x1 = prop.center_mm.x + hx;
        double const y0 = prop.center_mm.y - hy;
        double const y1 = prop.center_mm.y + hy;
        bool face_w = false, face_e = false, face_s = false, face_n = false;
        for (CourseOutlineBar const& b : bars) {
            double const bx0 = b.center_mm.x - b.half_extents_mm.x;
            double const bx1 = b.center_mm.x + b.half_extents_mm.x;
            double const by0 = b.center_mm.y - b.half_extents_mm.y;
            double const by1 = b.center_mm.y + b.half_extents_mm.y;
            EXPECT_GE(bx0, x0 - 1e-6);
            EXPECT_LE(bx1, x1 + 1e-6);
            EXPECT_GE(by0, y0 - 1e-6);
            EXPECT_LE(by1, y1 + 1e-6);
            EXPECT_NEAR(b.center_mm.z - b.half_extents_mm.z,
                        prop.floor_z_mm + k_course_prop_outline_lift_mm, 1e-6);
            EXPECT_GT(b.half_extents_mm.z, 0.0);
            face_w = face_w || std::abs(bx0 - x0) < 1e-6;
            face_e = face_e || std::abs(bx1 - x1) < 1e-6;
            face_s = face_s || std::abs(by0 - y0) < 1e-6;
            face_n = face_n || std::abs(by1 - y1) < 1e-6;
        }
        EXPECT_TRUE(face_w && face_e && face_s && face_n);
    }
}

TEST(CoursePropOutlineTest, NoTwoBarsOverlap) {
    std::vector<CourseOutlineBar> const bars = coursePropOutline(outlinedProp(1500.0, 1200.0));
    for (std::size_t i = 0; i < bars.size(); ++i) {
        for (std::size_t j = i + 1; j < bars.size(); ++j) {
            CourseOutlineBar const& a = bars[i];
            CourseOutlineBar const& b = bars[j];
            double const ox =
                a.half_extents_mm.x + b.half_extents_mm.x - std::abs(a.center_mm.x - b.center_mm.x);
            double const oy =
                a.half_extents_mm.y + b.half_extents_mm.y - std::abs(a.center_mm.y - b.center_mm.y);
            EXPECT_FALSE(ox > 1e-6 && oy > 1e-6) << i << " overlaps " << j;
        }
    }
}

TEST(CoursePropOutlineTest, TheOutlineDoesNotDependOnTheWeaponOrSuit) {
    CourseProp a = outlinedProp(1500.0, 1500.0);
    CourseProp b = a;
    b.weapon = W::k_none;
    b.suit = suit::SuitType::k_heavy;
    std::vector<CourseOutlineBar> const ba = coursePropOutline(a);
    std::vector<CourseOutlineBar> const bb = coursePropOutline(b);
    ASSERT_EQ(ba.size(), bb.size());
    for (std::size_t i = 0; i < ba.size(); ++i) {
        EXPECT_DOUBLE_EQ(ba[i].center_mm.x, bb[i].center_mm.x);
        EXPECT_DOUBLE_EQ(ba[i].center_mm.y, bb[i].center_mm.y);
        EXPECT_DOUBLE_EQ(ba[i].center_mm.z, bb[i].center_mm.z);
    }
}

}  // namespace
}  // namespace unbound::render
