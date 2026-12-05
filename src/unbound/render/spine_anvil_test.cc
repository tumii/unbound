/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The anvil on the spine ridge's top (pack_ridge.hpp) against its Doxygen: on a suit with an arm
// socket off the ridge's top. The anvil's extents are read through the documented formula, never
// as literals: the suits are re-tuned by hand.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/neck_form.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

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
FrameOffsetMm chestJoint(suit::SuitType suit) {
    return suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
}
// Mesh vertex `(right, up, forward)` in the bone frame of `joint` as `(right, forward, up)`.
V3 bodyPoint(EntityVertex const& v, FrameOffsetMm joint) {
    return {v.position[0] + whole(joint.right), v.position[2] + whole(joint.forward),
            v.position[1] + whole(joint.up)};
}

// The sockets whose root stands off the ridge's top (`|root.right| >= W_t`).
std::vector<ArmSocket> offRidgeSockets(suit::SuitType suit) {
    std::vector<ArmSocket> out;
    for (ArmSocket const& s : armSockets(suit)) {
        if (std::fabs(s.root[0]) >= topHalfWidth(suit)) out.push_back(s);
    }
    return out;
}

// `spineRidgeOutsideMm`'s `X`, `U` and `G`.
struct Anvil {
    double x = 0.0;
    double u = -std::numeric_limits<double>::infinity();
    double g = -std::numeric_limits<double>::infinity();
};
Anvil anvilOf(suit::SuitType suit) {
    Anvil a;
    for (ArmSocket const& s : offRidgeSockets(suit)) {
        double const j = s.joint_radius_mm;
        a.x = std::max(a.x, std::fabs(s.root[0]) + (k_arm_pad_radius_share * j) + (2.0 * k_t));
        a.u = std::max(a.u, s.root[2] - (k_socket_depth_share[0] * j));
        a.g = std::max(a.g, s.root[1] + k_socket_sink_mm + (k_arm_pad_radius_share * j));
    }
    a.u += k_t;
    a.g += k_t;
    return a;
}

std::vector<suit::SuitType> anvilSuits() {
    std::vector<suit::SuitType> out;
    for (suit::SuitType const suit : k_suits) {
        if (!offRidgeSockets(suit).empty()) out.push_back(suit);
    }
    return out;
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

TEST(SpineAnvilTest, SomeSuitHasAnAnvil) { EXPECT_FALSE(anvilSuits().empty()); }

TEST(SpineAnvilTest, TheAnvilStandsOnTheTopAndReachesPastTheSection) {
    for (suit::SuitType const suit : anvilSuits()) {
        Anvil const a = anvilOf(suit);
        EXPECT_GT(a.u, topOf(suit));
        EXPECT_GT(a.x, topHalfWidth(suit) + k_t);
        EXPECT_GT(a.g, rearPlane(suit));
    }
}

TEST(SpineAnvilTest, TheBoundsCoverTheAnvil) {
    for (suit::SuitType const suit : anvilSuits()) {
        Anvil const a = anvilOf(suit);
        PackBounds const box = spineRidgeBounds(suit);
        EXPECT_GE(box.high[0], a.x + (2.0 * k_t));
        EXPECT_EQ(box.low[0], -box.high[0]);
        EXPECT_GE(box.high[1], a.g + k_t);
        EXPECT_GE(box.high[2], a.u + (2.0 * k_t));
    }
}

// Calls `check(r, f, u)` on a grid over the anvil's box grown by `margin`, `u >= T - margin`.
template <typename Check>
void forAnvilGrid(suit::SuitType suit, double step, double margin, Check const& check) {
    Anvil const a = anvilOf(suit);
    for (double r = -a.x - margin; r <= a.x + margin; r += step) {
        for (double f = rearPlane(suit) - margin; f <= a.g + margin; f += step) {
            for (double u = topOf(suit) - margin; u <= a.u + margin; u += step) check(r, f, u);
        }
    }
}

TEST(SpineAnvilTest, NoPointAroundTheAnvilOutsideTheBoundsIsInsideAtAnyInset) {
    for (suit::SuitType const suit : anvilSuits()) {
        PackBounds const box = spineRidgeBounds(suit);
        for (double const inset : zeroAndLegalInsets(suit)) {
            SCOPED_TRACE(inset);
            std::size_t inside = 0;
            forAnvilGrid(suit, 5.0, 30.0, [&](double r, double f, double u) {
                double const value = spineRidgeOutsideMm(suit, r, f, u, inset);
                bool const in_box = r >= box.low[0] && r <= box.high[0] && f >= box.low[1] &&
                                    f <= box.high[1] && u >= box.low[2] && u <= box.high[2];
                if (!in_box) ASSERT_GE(value, 0.0) << r << " " << f << " " << u;
                if (value < 0.0 && u > topOf(suit)) ++inside;
            });
            EXPECT_GT(inside, 0U) << "the anvil stands above the top";
        }
    }
}

TEST(SpineAnvilTest, JustAboveTheTopNearTheMirrorPlaneTheAnvilIsInside) {
    for (suit::SuitType const suit : anvilSuits()) {
        double const u = topOf(suit) + 0.5;
        bool any = false;
        for (double f = rearPlane(suit); f <= anvilOf(suit).g && !any; f += 1.0) {
            any = spineRidgeOutsideMm(suit, 0.0, f, u) < 0.0;
        }
        EXPECT_TRUE(any);
    }
}

TEST(SpineAnvilTest, EveryInsidePointAtOrAboveTheTopKeepsTheNeckGapFromTheHelmetsSweep) {
    for (suit::SuitType const suit : anvilSuits()) {
        for (double const inset : zeroAndLegalInsets(suit)) {
            SCOPED_TRACE(inset);
            int checked = 0;
            forAnvilGrid(suit, 4.0, 2.0 * k_t, [&](double r, double f, double u) {
                if (u < topOf(suit)) return;
                if (spineRidgeOutsideMm(suit, r, f, u, inset) >= 0.0) return;
                ++checked;
                ASSERT_GE(helmetSweepOutsideMm(suit, r, f, u), k_neck_fillet_gap_mm)
                    << r << " " << f << " " << u;
            });
            EXPECT_GT(checked, 0);
        }
    }
}

// True when the ridge (at `inset`) or the drawn yoke, chest, neck or a shoulder joint holds
// `(r, f, u)`.
bool heldBelow(suit::SuitType suit, std::span<BodyPart const> body, double r, double f, double u,
               double inset) {
    if (spineRidgeOutsideMm(suit, r, f, u, inset) < 0.0) return true;
    return std::ranges::any_of(body, [&](BodyPart const& part) {
        bool const torso =
            part.kind == BodyPartKind::k_yoke || part.kind == BodyPartKind::k_chest ||
            part.kind == BodyPartKind::k_neck || part.kind == BodyPartKind::k_shoulder_joint;
        return torso && bodyPartOutsideMm(part, r, f, u) <= 0.0;
    });
}

TEST(SpineAnvilTest, UnderEveryPointOfAnOffRidgePadConeTheRidgeOrTorsoStartsWithinHalfAWall) {
    constexpr int k_heights = 16;
    constexpr int k_angles = 36;
    for (suit::SuitType const suit : anvilSuits()) {
        std::span<BodyPart const> const body = suitBody(suit);
        for (double const inset : zeroAndLegalInsets(suit)) {
            SCOPED_TRACE(inset);
            for (ArmSocket const& s : offRidgeSockets(suit)) {
                double const j = s.joint_radius_mm;
                double const f0 = s.root[1] + k_socket_sink_mm;
                // From the bottom circle to the top band's lower circle (`buildArmPadMesh`).
                double const d_low = k_socket_depth_share[0] * j;
                double const r_low = (k_socket_radius_share[0] * j) + k_socket_radius_extra_mm[0];
                double const d_high = (k_arm_pad_top_share * j) + k_arm_pad_bevel_mm;
                double const r_high = k_arm_pad_radius_share * j;
                for (int h = 0; h < k_heights; ++h) {
                    double const share = static_cast<double>(h) / (k_heights - 1);
                    double const u = s.root[2] - (d_low + ((d_high - d_low) * share));
                    double const radius = r_low + ((r_high - r_low) * share);
                    for (int k = 0; k < k_angles; ++k) {
                        double const a = (2.0 * std::numbers::pi * k) / k_angles;
                        double const r = s.root[0] + (radius * std::cos(a));
                        double const f = f0 + (radius * std::sin(a));
                        bool held = false;
                        for (double drop = 0.0; drop <= (k_t / 2.0) + 1e-9 && !held; drop += 0.5) {
                            held = heldBelow(suit, body, r, f, u - drop, inset);
                        }
                        EXPECT_TRUE(held)
                            << "socket " << s.root[0] << " height " << h << " angle " << k;
                    }
                }
            }
        }
    }
}

TEST(SpineAnvilTest, AcrossTheAnvilsRearBandTheSeatIsOnTheRearPlaneUpToItsEdges) {
    for (suit::SuitType const suit : anvilSuits()) {
        Anvil const a = anvilOf(suit);
        double const low = topOf(suit) + (2.0 * k_t);
        double const high = a.u - (2.0 * k_t);
        double const wide = a.x - (2.0 * k_t);
        ASSERT_LT(low, high);
        std::vector<double> const heights{low, low + 0.5, (low + high) / 2.0, high - 0.5, high};
        std::vector<double> across{0.0, wide / 2.0, wide - 0.5, wide};
        for (double r = 5.0; r < wide; r += 10.0) across.push_back(r);
        for (double const inset : zeroAndLegalInsets(suit)) {
            SCOPED_TRACE(inset);
            for (double const u : heights) {
                for (double const r : across) {
                    for (double const sr : {r, -r}) {
                        std::optional<SpineRidgeSeat> const seat =
                            spineRidgeRearSeat(suit, sr, u, inset);
                        ASSERT_TRUE(seat.has_value()) << sr << " " << u;
                        double const off = seat->point[1] - rearPlane(suit);
                        EXPECT_GE(off, -0.01) << sr << " " << u;
                        EXPECT_LE(off, k_t) << sr << " " << u;
                    }
                }
            }
        }
    }
}

TEST(SpineAnvilTest, AtAndAboveTheAnvilsTopTheSeatMisses) {
    for (suit::SuitType const suit : anvilSuits()) {
        Anvil const a = anvilOf(suit);
        for (double const inset : zeroAndLegalInsets(suit)) {
            for (double u = a.u; u <= a.u + (3.0 * k_t); u += 1.0) {
                for (double r = 0.0; r <= a.x + (2.0 * k_t); r += 5.0) {
                    EXPECT_FALSE(spineRidgeRearSeat(suit, r, u, inset).has_value())
                        << inset << " " << r << " " << u;
                }
            }
        }
    }
}

TEST(SpineAnvilTest, OnTheMirrorPlaneBetweenTheTopAndTheAnvilsTopTheSeatIsOnTheRearPlane) {
    for (suit::SuitType const suit : anvilSuits()) {
        Anvil const a = anvilOf(suit);
        double const u = (topOf(suit) + a.u) / 2.0;
        for (double const inset : zeroAndLegalInsets(suit)) {
            SCOPED_TRACE(inset);
            std::optional<SpineRidgeSeat> const seat = spineRidgeRearSeat(suit, 0.0, u, inset);
            ASSERT_TRUE(seat.has_value());
            EXPECT_LE(std::fabs(seat->point[1] - rearPlane(suit)), k_t);
        }
    }
}

TEST(SpineAnvilTest, TheMeshDrawsTheAnvilAtEveryInset) {
    for (suit::SuitType const suit : anvilSuits()) {
        FrameOffsetMm const chest = chestJoint(suit);
        for (double const inset : zeroAndLegalInsets(suit)) {
            SCOPED_TRACE(inset);
            EntityMeshData const mesh = buildSpineRidgeMesh(suit, chest, inset);
            EXPECT_TRUE(std::ranges::any_of(mesh.vertices, [&](EntityVertex const& v) {
                V3 const p = bodyPoint(v, chest);
                return std::fabs(p[0]) > topHalfWidth(suit) + k_t && p[2] > topOf(suit);
            }));
        }
    }
}

// --- smoke: the heavy's CORE and DEEP suit meshes draw the anvil under both arm sockets ---

TEST(SpineAnvilTest, TheHeavysCoreAndDeepPackSlotsDrawTheAnvilUnderBothSockets) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    FrameOffsetMm const chest = chestJoint(suit);
    std::span<BodyPart const> const core_body = suitCoreBody(suit);
    for (render::Faction const faction : {render::Faction::k_core, render::Faction::k_deep}) {
        SCOPED_TRACE(static_cast<int>(faction));
        auto const layers = buildSuitMeshes(suit, render::factionStyle(faction).mesh);
        int packs = 0;
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core_body[i].kind != BodyPartKind::k_backpack) continue;
            ++packs;
            EXPECT_TRUE(std::ranges::any_of(layers[i].base.vertices, [&](EntityVertex const& v) {
                V3 const p = bodyPoint(v, chest);
                return std::fabs(p[0]) > topHalfWidth(suit) + k_t && p[2] > topOf(suit);
            })) << "the slot draws the anvil";
        }
        EXPECT_EQ(packs, 1);
    }
    ASSERT_FALSE(offRidgeSockets(suit).empty()) << "the heavy carries an anvil";
    for (ArmSocket const& s : armSockets(suit)) {
        EXPECT_LT(spineRidgeOutsideMm(suit, s.root[0], s.root[1] + k_socket_sink_mm,
                                      s.root[2] - (k_socket_depth_share[0] * s.joint_radius_mm)),
                  0.0)
            << s.root[0];
    }
}

}  // namespace
}  // namespace unbound::render3d
