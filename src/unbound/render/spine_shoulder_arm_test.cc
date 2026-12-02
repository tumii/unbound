/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The spine ridge's shoulder arms and top extension (pack_ridge.hpp) against their Doxygen:
// `spineShoulderArm`, the arm's rear cut in `spineRidgeOutsideMm` and `packRidgeOutsideMm`, the
// helmet clause and the chest orbs' cavities over the extension, on every suit. Extents are read
// through the documented formulas, never as literals: the suits are re-tuned by hand.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/neck_form.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_t = k_pack_shell_mm;

double whole(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
BodyProportions const& proportions(suit::SuitType suit) {
    return suitGeometry(suit).body_proportions;
}
double topOf(suit::SuitType suit) { return whole(bodyLandmarks(proportions(suit)).backpack_top); }
double floorOf(suit::SuitType suit) { return whole(suitGeometry(suit).stow_floor_up); }
double rearPlane(suit::SuitType suit) {
    return whole(bodyLandmarks(proportions(suit)).backpack_rear);
}
double topHalfWidth(suit::SuitType suit) {
    return k_spine_ridge_width_share * whole(bodySilhouette(proportions(suit)).chest);
}
double coreBack(suit::SuitType suit, double up) {
    return -whole(torsoHalfForwardAt(proportions(suit), static_cast<int>(up) * mm));
}

V3 minus(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
double dot3(V3 const& a, V3 const& b) { return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]); }
double length3(V3 const& a) { return std::sqrt(dot3(a, a)); }
V3 along(V3 const& a, V3 const& b, double s) {
    return {a[0] + (s * (b[0] - a[0])), a[1] + (s * (b[1] - a[1])), a[2] + (s * (b[2] - a[2]))};
}

bool hasArm(suit::SuitType suit) {
    SpineShoulderArm const arm = spineShoulderArm(suit);
    return arm.end != arm.corner;
}

// Distance from `(|r|, f, u)` to the arm's segment `corner`–`end`.
double armDistance(suit::SuitType suit, double r, double f, double u) {
    SpineShoulderArm const arm = spineShoulderArm(suit);
    V3 const ab = minus(arm.end, arm.corner);
    V3 const ap = minus(V3{std::fabs(r), f, u}, arm.corner);
    double const len2 = dot3(ab, ab);
    double const s = len2 > 0.0 ? std::clamp(dot3(ap, ab) / len2, 0.0, 1.0) : 0.0;
    return length3(minus(ap, V3{s * ab[0], s * ab[1], s * ab[2]}));
}

// The right `k_shoulder` orb's centre.
V3 shoulderOrb(suit::SuitType suit) {
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (pod.role == ThrusterRole::k_shoulder && pod.side == ThrusterSide::k_right) {
            return {whole(pod.center.right), whole(pod.center.forward), whole(pod.center.up)};
        }
    }
    ADD_FAILURE() << "no right shoulder orb";
    return {};
}

// `|J.right|` of the drawn right shoulder joint.
double shoulderJointRight(suit::SuitType suit) {
    for (BodyPart const& part : suitBody(suit)) {
        if (part.kind == BodyPartKind::k_shoulder_joint && part.side == BodySide::k_right) {
            return std::fabs(whole(part.a.right));
        }
    }
    ADD_FAILURE() << "no right shoulder joint";
    return 0.0;
}

// `spineRidgeOutsideMm`'s anvil `X`, `U`, and whether the suit has one.
struct Anvil {
    bool present = false;
    double x = 0.0;
    double u = -std::numeric_limits<double>::infinity();
};
Anvil anvilOf(suit::SuitType suit) {
    Anvil a;
    for (ArmSocket const& s : armSockets(suit)) {
        if (std::fabs(s.root[0]) < topHalfWidth(suit)) continue;
        double const j = s.joint_radius_mm;
        a.present = true;
        a.x = std::max(a.x, std::fabs(s.root[0]) + (k_arm_pad_radius_share * j) + (2.0 * k_t));
        a.u = std::max(a.u, s.root[2] - (k_socket_depth_share[0] * j));
    }
    a.u += k_t;
    return a;
}

// Inset 0, the armour's own reach and half the room the precondition leaves.
std::vector<double> zeroAndLegalInsets(suit::SuitType suit) {
    double const room = std::min(coreBack(suit, topOf(suit)), coreBack(suit, floorOf(suit))) +
                        k_spine_ridge_sink_mm - rearPlane(suit);
    double const reach = whole(k_plate_seat_gap) + (3.0 * whole(armorLayout(suit).plate_thickness));
    std::vector<double> insets{0.0, room / 2.0};
    if (reach < room) insets.push_back(reach);
    return insets;
}

// Calls `check(r, f, u)` on a grid over the box of the arm's capsule, both sides, grown by
// `grow`.
template <typename Check>
void forArmBox(suit::SuitType suit, double step, double grow, Check const& check) {
    SpineShoulderArm const arm = spineShoulderArm(suit);
    double const reach = k_spine_arm_radius_mm + grow;
    V3 low{};
    V3 high{};
    for (std::size_t k = 0; k < 3; ++k) {
        low[k] = std::min(arm.corner[k], arm.end[k]) - reach;
        high[k] = std::max(arm.corner[k], arm.end[k]) + reach;
    }
    for (double r = -high[0]; r <= high[0]; r += step) {
        if (std::fabs(r) < low[0]) continue;
        for (double f = low[1]; f <= high[1]; f += step) {
            for (double u = low[2]; u <= high[2]; u += step) check(r, f, u);
        }
    }
}

TEST(SpineShoulderArmTest, SomeSuitHasAnArm) { EXPECT_TRUE(std::ranges::any_of(k_suits, hasArm)); }

TEST(SpineShoulderArmTest, TheCornerIsInsideTheSpineRidgeAndTheDrawnPack) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        V3 const c = spineShoulderArm(suit).corner;
        EXPECT_LT(spineRidgeOutsideMm(suit, c[0], c[1], c[2]), 0.0);
        EXPECT_LT(packRidgeOutsideMm(suit, c[0], c[1], c[2]), 0.0);
    }
}

TEST(SpineShoulderArmTest, TheEndLiesOnTheSegmentFromTheCornerTowardTheOrbWithinTheReach) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        SpineShoulderArm const arm = spineShoulderArm(suit);
        V3 const toward = minus(shoulderOrb(suit), arm.corner);
        V3 const step = minus(arm.end, arm.corner);
        double const s = dot3(step, toward) / dot3(toward, toward);
        EXPECT_GE(s, 0.0);
        EXPECT_LE(s, 1.0);
        for (std::size_t k = 0; k < 3; ++k) EXPECT_NEAR(step[k], s * toward[k], 1e-6) << k;
        // The reach bound only on a suit with an arm: with the anvil `end == corner` sits at the
        // anvil's corner, past the reach.
        if (hasArm(suit)) {
            EXPECT_LE(arm.end[0], (k_spine_arm_reach_share * shoulderJointRight(suit)) + 1e-6);
        }
    }
}

TEST(SpineShoulderArmTest, EveryPointOnTheArmsSegmentIsInsideTheSpineRidge) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        SpineShoulderArm const arm = spineShoulderArm(suit);
        for (int i = 0; i <= 100; ++i) {
            V3 const p = along(arm.corner, arm.end, i / 100.0);
            EXPECT_LT(spineRidgeOutsideMm(suit, p[0], p[1], p[2]), 0.0) << i;
            EXPECT_LT(spineRidgeOutsideMm(suit, -p[0], p[1], p[2]), 0.0) << "mirror " << i;
        }
    }
}

TEST(SpineShoulderArmTest, EveryPointWithinTheArmRadiusKeepsTheColumnsAtACell) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        int checked = 0;
        forArmBox(suit, 3.0, 0.0, [&](double r, double f, double u) {
            if (r < 0.0 || armDistance(suit, r, f, u) > k_spine_arm_radius_mm) return;
            ++checked;
            ASSERT_LE(exhaustCarveMm(rays, Vec3<double>{r, f, u}), -k_pack_cell_mm)
                << r << " " << f << " " << u;
        });
        EXPECT_GT(checked, 0);
    }
}

TEST(SpineShoulderArmTest, OnASuitWithTheAnvilTheArmIsTheAnvilsRearCorner) {
    int anvils = 0;
    for (suit::SuitType const suit : k_suits) {
        Anvil const a = anvilOf(suit);
        if (!a.present) continue;
        ++anvils;
        SpineShoulderArm const arm = spineShoulderArm(suit);
        EXPECT_EQ(arm.end, arm.corner);
        EXPECT_NEAR(arm.corner[0], a.x - (2.0 * k_t), 1e-9);
        EXPECT_NEAR(arm.corner[1], rearPlane(suit) + (3.0 * k_t), 1e-9);
        EXPECT_NEAR(arm.corner[2], a.u - (2.0 * k_t), 1e-9);
    }
    EXPECT_GT(anvils, 0);
}

TEST(SpineShoulderArmTest, AskingTwiceGivesTheSameArm) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(spineShoulderArm(suit).corner, spineShoulderArm(suit).corner);
        EXPECT_EQ(spineShoulderArm(suit).end, spineShoulderArm(suit).end);
    }
}

TEST(SpineShoulderArmTest, TheBoundsCoverBothArmsGrownByTheRadiusAndTwoWalls) {
    for (suit::SuitType const suit : k_suits) {
        if (!hasArm(suit)) continue;
        SCOPED_TRACE(static_cast<int>(suit));
        SpineShoulderArm const arm = spineShoulderArm(suit);
        PackBounds const box = spineRidgeBounds(suit);
        double const grow = k_spine_arm_radius_mm + (2.0 * k_t);
        for (V3 const& p : {arm.corner, arm.end}) {
            EXPECT_GE(box.high[0], p[0] + grow);
            EXPECT_LE(box.low[0], -p[0] - grow);
            EXPECT_LE(box.low[1], p[1] - grow);
            EXPECT_GE(box.high[1], p[1] + grow);
            EXPECT_LE(box.low[2], p[2] - grow);
            EXPECT_GE(box.high[2], p[2] + grow);
        }
    }
}

// The arm's rear cut: within two walls of the capsule nothing behind the pack's rear plane is
// inside, in either function, at any inset.
TEST(SpineShoulderArmTest, NearTheArmNothingBehindTheRearPlaneIsInsideEitherRidge) {
    for (suit::SuitType const suit : k_suits) {
        if (!hasArm(suit)) continue;
        SCOPED_TRACE(static_cast<int>(suit));
        double const rear = rearPlane(suit);
        int checked = 0;
        forArmBox(suit, 2.0, 2.0 * k_t, [&](double r, double f, double u) {
            if (f >= rear) return;
            if (armDistance(suit, r, f, u) > k_spine_arm_radius_mm + (2.0 * k_t)) return;
            ++checked;
            ASSERT_GE(packRidgeOutsideMm(suit, r, f, u), 0.0) << r << " " << f << " " << u;
            for (double const inset : zeroAndLegalInsets(suit)) {
                ASSERT_GE(spineRidgeOutsideMm(suit, r, f, u, inset), 0.0)
                    << "inset " << inset << " at " << r << " " << f << " " << u;
            }
        });
        EXPECT_GT(checked, 0) << "the capsule grown by two walls reaches behind the plane";
    }
}

TEST(SpineShoulderArmTest, EveryInsidePointAtOrAboveTheTopKeepsTheNeckGap) {
    for (suit::SuitType const suit : k_suits) {
        if (!hasArm(suit)) continue;
        SCOPED_TRACE(static_cast<int>(suit));
        double const low = topOf(suit);
        for (double const inset : zeroAndLegalInsets(suit)) {
            SCOPED_TRACE(inset);
            int checked = 0;
            forArmBox(suit, 3.0, 2.0 * k_t, [&](double r, double f, double u) {
                if (u < low || spineRidgeOutsideMm(suit, r, f, u, inset) >= 0.0) return;
                ++checked;
                ASSERT_GE(helmetSweepOutsideMm(suit, r, f, u), k_neck_fillet_gap_mm)
                    << r << " " << f << " " << u;
            });
            EXPECT_GT(checked, 0);
        }
    }
}

// The cavity clause of `packRidgeOutsideMm` sampled over the top extension's part of the bounds.
TEST(SpineShoulderArmTest, OverTheTopExtensionEveryPointInAChestOrbsCavityIsOutsideThePack) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        std::vector<std::pair<V3, double>> orbs;
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            if (thrusterBone(pod) != Bone::k_chest) continue;
            orbs.push_back(
                {{whole(pod.center.right), whole(pod.center.forward), whole(pod.center.up)},
                 whole(pod.radius)});
        }
        ASSERT_FALSE(orbs.empty());
        PackBounds const box = spineRidgeBounds(suit);
        double const low = topOf(suit) - k_spine_arm_radius_mm - (4.0 * k_t);
        for (double r = box.low[0] - 20.0; r <= box.high[0] + 20.0; r += 4.0) {
            for (double f = box.low[1] - 20.0; f <= box.high[1] + 20.0; f += 4.0) {
                for (double u = low; u <= box.high[2] + 20.0; u += 4.0) {
                    for (auto const& [c, radius] : orbs) {
                        if (length3(minus(V3{r, f, u}, c)) >= radius + k_pack_orb_gap_mm) {
                            continue;
                        }
                        ++checked;
                        ASSERT_GT(packRidgeOutsideMm(suit, r, f, u), 0.0)
                            << r << " " << f << " " << u;
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0) << "some cavity reaches the extension's part of the bounds";
}

}  // namespace
}  // namespace unbound::render3d
