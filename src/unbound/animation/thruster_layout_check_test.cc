// thruster_layout_check.hpp: the box distance, the capsule poke, the 9-pose check set and its
// scenes and the stow fit, from the header's Doxygen.

#include "src/unbound/animation/thruster_layout_check.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
MilliMeterF64 const k_len = 3000.0 * mm;

double toMm(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

std::size_t jetIndex(int out, int forward, int up) {
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        JetDirection const g = k_jet_directions[k];
        if (g.out == out && g.forward == forward && g.up == up) return k;
    }
    ADD_FAILURE() << "no jet direction";
    return 0;
}

/// \brief The first right twin of a chest-borne pan-only (main) role, as its pair index.
std::size_t mainPair(ThrusterLayout const& layout) {
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        ThrusterRole const role = layout.right[q].role;
        if (role == ThrusterRole::k_main_upper || role == ThrusterRole::k_main_upper_outer ||
            role == ThrusterRole::k_main_lower_outer) {
            return q;
        }
    }
    return 0;
}

// --- weaponBoxOutsideMm ---

WeaponBoxPose box(Vec3<double> right, Vec3<double> up, Vec3<double> forward) {
    return WeaponBoxPose{.center = Vec3<Length>{100.0 * mm, -50.0 * mm, 900.0 * mm},
                         .forward = forward,
                         .right = right,
                         .up = up,
                         .half_extents = Vec3<Length>{40.0 * mm, 20.0 * mm, 70.0 * mm}};
}

Vec3<double> pointOf(WeaponBoxPose const& b, double x, double y, double z) {
    Vec3<double> const c{b.center.x.numerical_value_in(mm), b.center.y.numerical_value_in(mm),
                         b.center.z.numerical_value_in(mm)};
    return c + (b.right * x) + (b.up * y) + (b.forward * z);
}

TEST(WeaponBoxOutsideTest, IsTheExactSignedDistanceOfAnAxisAlignedAndARotatedBox) {
    double const a = std::numbers::pi / 6.0;
    for (WeaponBoxPose const& b :
         {box({1, 0, 0}, {0, 1, 0}, {0, 0, 1}),
          box({std::cos(a), std::sin(a), 0}, {-std::sin(a), std::cos(a), 0}, {0, 0, 1})}) {
        EXPECT_NEAR(weaponBoxOutsideMm(b, pointOf(b, 0, 0, 0)), -20.0, 1e-9) << "centre";
        EXPECT_NEAR(weaponBoxOutsideMm(b, pointOf(b, 0, 10, 0)), -10.0, 1e-9) << "inside";
        EXPECT_NEAR(weaponBoxOutsideMm(b, pointOf(b, 40, 5, -30)), 0.0, 1e-9) << "on a face";
        EXPECT_NEAR(weaponBoxOutsideMm(b, pointOf(b, 47, 5, -30)), 7.0, 1e-9) << "outside a face";
        EXPECT_NEAR(weaponBoxOutsideMm(b, pointOf(b, 43, 24, 0)), 5.0, 1e-9) << "outside an edge";
        EXPECT_NEAR(weaponBoxOutsideMm(b, pointOf(b, -42, -22, 71)), 3.0, 1e-9)
            << "outside a corner";
    }
}

// --- thrusterCapsulePokeMm ---

TEST(ThrusterCapsulePokeTest, IsZeroInsideAndTheWholeMillimetresPokingOutRoundedUp) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterGeometry pod = suitThrusters(suit)[1];
        pod.center = {.right = 0 * mm, .forward = 0 * mm, .up = 1000 * mm};
        EXPECT_EQ(thrusterCapsulePokeMm(suit, pod), 0) << suit::name(suit);
        // The first whole millimetre out that pokes, then e more.
        I32 k = 0;
        while (thrusterCapsulePokeMm(suit, pod) == 0) {
            pod.center.right = (++k) * mm;
            ASSERT_LT(k, 2000);
        }
        I64 const first = thrusterCapsulePokeMm(suit, pod);
        EXPECT_EQ(first, 1) << suit::name(suit);
        pod.center.right = (k + 7) * mm;
        EXPECT_EQ(thrusterCapsulePokeMm(suit, pod), first + 7) << suit::name(suit);
        // A fraction past a whole millimetre rounds up.
        pod.center.forward = 1 * mm;
        EXPECT_EQ(thrusterCapsulePokeMm(suit, pod), first + 8) << suit::name(suit);
        pod.center = {.right = -(k + 7) * mm, .forward = 0 * mm, .up = 1000 * mm};
        EXPECT_EQ(thrusterCapsulePokeMm(suit, pod), first + 7) << "either side";
    }
}

TEST(StowFitDeferredTest, IsTheHeavyOnly) {
    EXPECT_FALSE(stowFitDeferred(suit::SuitType::k_light));
    EXPECT_FALSE(stowFitDeferred(suit::SuitType::k_medium));
    EXPECT_TRUE(stowFitDeferred(suit::SuitType::k_heavy));
}

// --- thrusterCheckPoses, thrusterCheckScene ---

TEST(ThrusterCheckPosesTest, AreTheNineDocumentedPosesInOrder) {
    std::vector<ThrusterCheckPose> const p = thrusterCheckPoses();
    ASSERT_EQ(p.size(), 9u);
    std::array<std::string_view, 9> const names = {
        "rest",       "root_pitch+",   "root_roll+",    "stand_view+60", "root_pitch-",
        "root_roll-", "stand_view-60", "stand_view-89", "stand_view+89"};
    std::array<double, 9> const pitch = {0, 0, 0, 60, 0, 0, -60, -89, 89};
    for (std::size_t k = 0; k < 9; ++k) {
        EXPECT_EQ(std::string_view{p[k].name}, names[k]) << k;
        EXPECT_EQ(p[k].view_pitch_deg, pitch[k]) << k;
        EXPECT_EQ(p[k].standing_target, names[k].starts_with("stand_view")) << k;
    }
    EXPECT_EQ(p[0].motion.root_pitch, BodyMotion{}.root_pitch);
    EXPECT_EQ(p[0].motion.root_roll, BodyMotion{}.root_roll);
    EXPECT_EQ(p[1].motion.root_pitch, k_air_lean_max);
    EXPECT_EQ(p[2].motion.root_roll, k_air_lean_max);
    EXPECT_EQ(p[4].motion.root_pitch, -k_air_lean_max);
    EXPECT_EQ(p[5].motion.root_roll, -k_air_lean_max);
}

TEST(ThrusterCheckSceneTest, IsAJettingAgentAtTheOriginFacingPlusYAtThePosesPitch) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCheckPose const& pose : thrusterCheckPoses()) {
            ThrusterCheckScene const s = thrusterCheckScene(suit, pose);
            SCOPED_TRACE(pose.name);
            EXPECT_EQ(s.state.suit_type, suit);
            EXPECT_TRUE(s.state.body.jetting);
            EXPECT_EQ(s.state.body.grounded, pose.standing_target);
            double const p = pose.view_pitch_deg * std::numbers::pi / 180.0;
            EXPECT_NEAR(s.aim.frame.x, 0.0, 1e-12);
            EXPECT_NEAR(s.aim.frame.y, std::cos(p), 1e-12);
            EXPECT_NEAR(s.aim.frame.z, std::sin(p), 1e-12);
            if (!pose.standing_target) {
                EXPECT_EQ(s.motion.root_pitch, pose.motion.root_pitch);
                EXPECT_EQ(s.motion.root_roll, pose.motion.root_roll);
            }
        }
    }
}

// --- stowFitDepthMm ---

TEST(StowFitDepthTest, IsZeroOnTheLightAndTheMediumRows) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        EXPECT_EQ(stowFitDepthMm(suit, suitThrusterCandidate(suit)), 0) << suit::name(suit);
    }
    I64 const heavy =
        stowFitDepthMm(suit::SuitType::k_heavy, suitThrusterCandidate(suit::SuitType::k_heavy));
    EXPECT_GE(heavy, 0);
    std::printf("[measured] heavy stow fit depth %lld mm (deferred, D34)\n",
                static_cast<long long>(heavy));
}

TEST(StowFitDepthTest, GrowsWhenTheFloorRisesIntoTheMediumStowAndIsNeverNegative) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    ThrusterCandidate const row = suitThrusterCandidate(suit);
    BodyLandmarks const land = bodyLandmarks(row.body);
    std::size_t const q = mainPair(row.layout);
    I64 last = 0;
    bool grew = false;
    for (I32 lift = 0; lift <= 400; lift += 20) {
        ThrusterCandidate c = row;
        c.layout.right[q].center.up += lift * mm;
        if (c.layout.right[q].center.up + c.layout.pod_radius >= land.backpack_top) break;
        I64 const depth = stowFitDepthMm(suit, c);
        EXPECT_GE(depth, 0) << lift;
        EXPECT_GE(depth, last) << "a higher floor never fits better, lift " << lift;
        grew = grew || depth > 0;
        last = depth;
    }
    EXPECT_TRUE(grew) << "raising the small stow into the medium stow must cost";
    EXPECT_EQ(stowFitDepthMm(suit, row), 0) << "lowered back";
}

TEST(StowFitDepthTest, IsZeroOnASuitWithoutBothCarriers) {
    for (suit::SuitType const suit : k_suits) {
        suit::WeaponCapacity const cap = suit::describe(suit).capacity;
        if (cap.small > 0 && cap.medium > 0) continue;
        ThrusterCandidate c = suitThrusterCandidate(suit);
        c.layout.right[mainPair(c.layout)].center.up += 200 * mm;
        EXPECT_EQ(stowFitDepthMm(suit, c), 0) << suit::name(suit);
    }
}

}  // namespace
}  // namespace unbound
