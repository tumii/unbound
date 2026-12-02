/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/forearm_mount.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/forearm_hull.hpp"
#include "unbound/modelling/suit/forearm_mounts.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// forearm_mount.hpp against its Doxygen: the carried point, the ridge box's face relations, the
// rested side arm, melee grip and rail as ridge boxes of their documented inputs, and the grab
// hand's axes. Bones are the rest bone and arbitrary rigid motions of it; no hull or box number is
// pinned.
namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<weapon::WeaponType, 6> k_side_arms = {
    weapon::WeaponType::k_pistol,     weapon::WeaponType::k_shotgun,
    weapon::WeaponType::k_thumper,    weapon::WeaponType::k_ball_launcher,
    weapon::WeaponType::k_impaler_xs, weapon::WeaponType::k_imploder_xs};
constexpr std::array<weapon::WeaponType, 2> k_melee_weapons = {weapon::WeaponType::k_sword,
                                                               weapon::WeaponType::k_shock_baton};
constexpr MilliMeterF64 k_tol = 1e-6 * mm;

// `v` turned by `angle` about the unit `axis` (Rodrigues).
Vec3<double> turned(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

// The rest bone of `hull`: origin on the elbow, unit body axes.
BoneFrame restBone(ForearmHull const& hull) {
    return BoneFrame{.origin = hull.elbow,
                     .right = Vec3<double>{1.0, 0.0, 0.0},
                     .forward = Vec3<double>{0.0, 1.0, 0.0},
                     .up = Vec3<double>{0.0, 0.0, 1.0}};
}

// A rigid motion: turn by `angle` about `axis` (unit), then move the origin to `origin`.
struct Motion {
    Vec3<double> axis;
    double angle;
    Vec3<Length> origin;
};

std::vector<Motion> motions() {
    return {
        {normalized(Vec3<double>{0.3, -0.5, 0.8}), 1.1,
         Vec3<Length>{120.0 * mm, -340.0 * mm, 980.0 * mm}},
        {normalized(Vec3<double>{-0.9, 0.1, 0.2}), -2.4,
         Vec3<Length>{-60.0 * mm, 15.0 * mm, 1400.0 * mm}},
        {Vec3<double>{0.0, 0.0, 1.0}, 3.0, Vec3<Length>{5.0 * mm, 5.0 * mm, 5.0 * mm}},
    };
}

BoneFrame movedBone(Motion const& m) {
    return BoneFrame{.origin = m.origin,
                     .right = turned(Vec3<double>{1.0, 0.0, 0.0}, m.axis, m.angle),
                     .forward = turned(Vec3<double>{0.0, 1.0, 0.0}, m.axis, m.angle),
                     .up = turned(Vec3<double>{0.0, 0.0, 1.0}, m.axis, m.angle)};
}

void expectNear(Vec3<Length> const& want, Vec3<Length> const& got) {
    EXPECT_QUANTITY_NEAR(want.x, got.x, k_tol);
    EXPECT_QUANTITY_NEAR(want.y, got.y, k_tol);
    EXPECT_QUANTITY_NEAR(want.z, got.z, k_tol);
}

void expectNear(Vec3<double> const& want, Vec3<double> const& got) {
    EXPECT_NEAR(want.x, got.x, 1e-9);
    EXPECT_NEAR(want.y, got.y, 1e-9);
    EXPECT_NEAR(want.z, got.z, 1e-9);
}

void expectSameBox(WeaponBoxPose const& want, WeaponBoxPose const& got) {
    expectNear(want.center, got.center);
    expectNear(want.forward, got.forward);
    expectNear(want.right, got.right);
    expectNear(want.up, got.up);
    expectNear(want.half_extents, got.half_extents);
}

std::vector<BoneFrame> bonesOf(ForearmHull const& hull) {
    std::vector<BoneFrame> out{restBone(hull)};
    for (Motion const& m : motions()) out.push_back(movedBone(m));
    return out;
}

// --- forearmMountPoint ---

TEST(ForearmMountPointTest, TheRestBoneLeavesTheRestPointWhereItIs) {
    for (suit::SuitType const suit : k_suits) {
        for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
            ForearmHull const hull = forearmHull(suit, side);
            for (Vec3<Length> const p : {hull.elbow, forearmRidgePoint(hull, hull.front_along),
                                         Vec3<Length>{-300.0 * mm, 77.0 * mm, 1500.0 * mm}}) {
                expectNear(p, forearmMountPoint(restBone(hull), hull, p));
            }
        }
    }
}

TEST(ForearmMountPointTest, ATurnedAndMovedBoneCarriesThePointRigidly) {
    ForearmHull const hull = forearmHull(suit::SuitType::k_medium, BodySide::k_right);
    std::array<Vec3<Length>, 3> const points = {hull.elbow,
                                                forearmRidgePoint(hull, hull.front_along),
                                                Vec3<Length>{-300.0 * mm, 77.0 * mm, 1500.0 * mm}};
    for (Motion const& m : motions()) {
        BoneFrame const bone = movedBone(m);
        expectNear(bone.origin, forearmMountPoint(bone, hull, hull.elbow));
        for (Vec3<Length> const& p : points) {
            Vec3<Length> const q = forearmMountPoint(bone, hull, p);
            EXPECT_QUANTITY_NEAR(magnitude(p - hull.elbow), magnitude(q - bone.origin), k_tol);
            for (Vec3<Length> const& r : points) {
                EXPECT_QUANTITY_NEAR(magnitude(p - r),
                                     magnitude(q - forearmMountPoint(bone, hull, r)), k_tol);
            }
        }
    }
}

// --- forearmRidgeBox ---

// The face relations of forearmRidgeBox's \detail for `half` on `bone`: the `+up` face centre on
// the carried ridge line, the `+up` face in the plane through that line with the carried normal,
// the front face's top-edge centre on the carried front-edge point; orthonormal right-handed axes.
void expectRidgeBoxRelations(ForearmHull const& hull, Vec3<Length> const& half,
                             BoneFrame const& bone) {
    WeaponBoxPose const box = forearmRidgeBox(hull, half, bone);
    Vec3<double> const v = boneDirection(bone, forearmRidgeDirection(hull));
    Vec3<double> const n = boneDirection(bone, forearmRidgeNormal(hull));
    Vec3<Length> const front =
        forearmMountPoint(bone, hull, forearmRidgePoint(hull, hull.front_along));

    expectNear(half, box.half_extents);
    EXPECT_NEAR(magnitude(box.forward), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(box.right), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(box.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(box.forward, box.right), 0.0, 1e-9);
    EXPECT_NEAR(dot(box.forward, box.up), 0.0, 1e-9);
    EXPECT_NEAR(dot(box.right, box.up), 0.0, 1e-9);
    expectNear(cross(box.right, box.forward), box.up);

    // Lies along the ridge, its +up face toward the armour.
    expectNear(v, box.forward);
    expectNear(n * -1.0, box.up);

    Vec3<Length> const top = box.center + box.up * half.y;
    Vec3<Length> const off = top - front;
    expectNear(Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm}, off - v * dot(off, v));
    EXPECT_QUANTITY_NEAR(dot(off, n), 0.0 * mm, k_tol);
    expectNear(front, top + box.forward * half.z);
}

TEST(ForearmRidgeBoxTest, ItsFacesMeetTheRidgeOnEveryBoneForAnyHalfExtents) {
    std::array<Vec3<Length>, 5> const halves = {
        Vec3<Length>{15.0 * mm, 10.0 * mm, 50.0 * mm}, Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm},
        Vec3<Length>{4.0 * mm, 0.0 * mm, 90.0 * mm}, Vec3<Length>{0.0 * mm, 30.0 * mm, 0.0 * mm},
        Vec3<Length>{40.0 * mm, 2.5 * mm, 200.0 * mm}};
    for (suit::SuitType const suit : k_suits) {
        for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
            ForearmHull const hull = forearmHull(suit, side);
            for (BoneFrame const& bone : bonesOf(hull)) {
                for (Vec3<Length> const& half : halves) {
                    SCOPED_TRACE(std::string(suit::name(suit)) +
                                 (side == BodySide::k_left ? " left" : " right"));
                    expectRidgeBoxRelations(hull, half, bone);
                }
            }
        }
    }
}

// --- sidearmRestBox / meleeRestBox / meleeRailBox ---

TEST(SidearmRestBoxTest, IsTheRightRidgeBoxOfTheFoldedSideArm) {
    ForearmHull const any = forearmHull(suit::SuitType::k_medium, BodySide::k_right);
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_right);
        for (weapon::WeaponType const w : k_side_arms) {
            for (BoneFrame const& bone : bonesOf(any)) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
                expectSameBox(
                    forearmRidgeBox(hull, weaponFrameVec(weaponFoldedHalfExtents(w)), bone),
                    sidearmRestBox(suit, w, bone));
            }
        }
    }
}

TEST(MeleeRestBoxTest, IsTheLeftRidgeBoxOfTheFoldedGrip) {
    ForearmHull const any = forearmHull(suit::SuitType::k_medium, BodySide::k_left);
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_left);
        for (weapon::WeaponType const w : k_melee_weapons) {
            for (BoneFrame const& bone : bonesOf(any)) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
                expectSameBox(
                    forearmRidgeBox(hull, weaponFrameVec(weaponFoldedHalfExtents(w)), bone),
                    meleeRestBox(suit, w, bone));
            }
        }
    }
}

TEST(MeleeRailBoxTest, IsTheLeftRidgeBoxOfTheRailSectionAlongTheGripsLength) {
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_left);
        for (BoneFrame const& bone : bonesOf(hull)) {
            Vec3<Length> const half{MilliMeterF64{k_melee_rail_section.width} * 0.5,
                                    MilliMeterF64{k_melee_rail_section.thickness} * 0.5,
                                    MilliMeterF64{k_melee_grip_half_extents.forward}};
            expectSameBox(forearmRidgeBox(hull, half, bone), meleeRailBox(suit, bone));
        }
    }
}

// The rail runs along the rested grip's ridge stretch: their `+up` face centres coincide and the
// rail is as long as the grip.
TEST(MeleeRailBoxTest, CoversTheRestedGripsRidgeStretch) {
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_left);
        for (weapon::WeaponType const w : k_melee_weapons) {
            for (BoneFrame const& bone : bonesOf(hull)) {
                WeaponBoxPose const rail = meleeRailBox(suit, bone);
                WeaponBoxPose const grip = meleeRestBox(suit, w, bone);
                expectNear(grip.center + grip.up * grip.half_extents.y,
                           rail.center + rail.up * rail.half_extents.y);
                EXPECT_QUANTITY_NEAR(grip.half_extents.z, rail.half_extents.z, k_tol);
                expectNear(grip.forward, rail.forward);
            }
        }
    }
}

// --- meleeGrabHandAxes ---

TEST(MeleeGrabHandAxesTest, AreUnitOrthogonalAndForwardIsAcrossTheCarriedRidge) {
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_left);
        for (BoneFrame const& bone : bonesOf(hull)) {
            HandAxes const x = meleeGrabHandAxes(suit, bone);
            EXPECT_NEAR(magnitude(x.forward), 1.0, 1e-9) << suit::name(suit);
            EXPECT_NEAR(magnitude(x.up), 1.0, 1e-9) << suit::name(suit);
            EXPECT_NEAR(dot(x.forward, x.up), 0.0, 1e-9) << suit::name(suit);
            EXPECT_NEAR(dot(x.forward, boneDirection(bone, forearmRidgeDirection(hull))), 0.0, 1e-9)
                << suit::name(suit);
        }
    }
}

TEST(MeleeGrabHandAxesTest, OnTheRestBoneForwardPointsLeftAndUpPointsUp) {
    for (suit::SuitType const suit : k_suits) {
        HandAxes const x = meleeGrabHandAxes(suit, restBone(forearmHull(suit, BodySide::k_left)));
        EXPECT_LT(x.forward.x, 0.0) << suit::name(suit);
        EXPECT_GT(x.up.z, 0.0) << suit::name(suit);
    }
}

TEST(MeleeGrabHandAxesTest, TurnWithTheBone) {
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_left);
        HandAxes const rest = meleeGrabHandAxes(suit, restBone(hull));
        for (Motion const& m : motions()) {
            HandAxes const moved = meleeGrabHandAxes(suit, movedBone(m));
            expectNear(turned(rest.forward, m.axis, m.angle), moved.forward);
            expectNear(turned(rest.up, m.axis, m.angle), moved.up);
        }
    }
}

}  // namespace
}  // namespace unbound
