/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// thruster_mount.hpp: the arm sockets, the integrated pack and the chest
// base, from the header's Doxygen.

#include "src/unbound/animation/thruster_mount.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound {
namespace {

using V3 = std::array<double, 3>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

double toMm(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
V3 toV3(FrameOffsetMm const& o) { return {toMm(o.right), toMm(o.forward), toMm(o.up)}; }
V3 add(V3 const& a, V3 const& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V3 scale(V3 const& a, double s) { return {a[0] * s, a[1] * s, a[2] * s}; }
double dotV(V3 const& a, V3 const& b) { return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]); }
double norm(V3 const& a) { return std::sqrt(dotV(a, a)); }
V3 mirror(V3 const& a) { return {-a[0], a[1], a[2]}; }

void expectNear(V3 const& expected, V3 const& actual, double tol, char const* what) {
    for (std::size_t k = 0; k < 3; ++k)
        EXPECT_NEAR(expected[k], actual[k], tol) << what << " " << k;
}

double outside(BodyPart const& part, V3 const& p) {
    return bodyPartOutsideMm(part, p[0], p[1], p[2]);
}

BodyPart const& partOf(std::array<BodyPart, k_body_part_max> const& body, BodyPartKind kind,
                       BodySide side = BodySide::k_center) {
    for (BodyPart const& part : body) {
        if (part.kind == kind && part.side == side) return part;
    }
    ADD_FAILURE() << "no part " << static_cast<int>(kind);
    return body[0];
}

// The bottom of every arm socket's cup (its deepest axis point below the root, on the axis moved
// `k_socket_sink_mm` forward) lies strictly inside the drawn yoke, the integrated pack or the pack
// body, on every suit.
TEST(ArmSocketsTest,
     EverySocketsBottomLiesStrictlyInsideTheDrawnYokeTheIntegratedPackOrThePackBody) {
    double const deepest =
        std::max({k_socket_depth_share[0], k_socket_depth_share[1], k_socket_depth_share[2]});
    for (suit::SuitType const suit : k_suits) {
        BodyPart const pack = integratedPackPart(suit);
        BodyPart const& yoke = partOf(suitGeometry(suit).body, BodyPartKind::k_yoke);
        for (ArmSocket const& s : armSockets(suit)) {
            V3 const bottom = add(s.root, V3{0.0, k_socket_sink_mm, -deepest * s.joint_radius_mm});
            double const body = packBodyOutsideMm(suit, bottom[0], bottom[1], bottom[2]);
            bool const buried =
                outside(pack, bottom) < 0.0 || outside(yoke, bottom) < 0.0 || body < 0.0;
            EXPECT_TRUE(buried) << suit::name(suit) << " pack " << outside(pack, bottom) << " yoke "
                                << outside(yoke, bottom) << " pack body " << body;
            EXPECT_LT(armSocketOutsideMm(s, bottom[0], bottom[1], bottom[2]), 1e-9)
                << "the bottom is on the cup";
        }
    }
}

// --- armSockets, armSocketOutsideMm ---

TEST(ArmSocketsTest, AreTheUtilityRootThenTheLargeArmsRootWithTheirJointRadii) {
    for (suit::SuitType const suit : k_suits) {
        SuitGeometry const& g = suitGeometry(suit);
        std::vector<ArmSocket> const s = armSockets(suit);
        bool const large = g.carriers.large_arm.segment_count > 0;
        ASSERT_EQ(s.size(), large ? 2u : 1u) << suit::name(suit);
        expectNear(toV3(g.arm.root), s[0].root, 0.0, "utility root");
        EXPECT_NEAR(s[0].joint_radius_mm,
                    toMm(g.arm.segment_radius) * k_arm_elbow_joint_radius_scale, 1e-9);
        if (!large) continue;
        expectNear(toV3(g.carriers.large_arm.root), s[1].root, 0.0, "large root");
        expectNear(mirror(s[0].root), s[1].root, 0.0, "the utility root's twin");
        EXPECT_NEAR(s[1].joint_radius_mm,
                    toMm(g.carriers.large_arm.segment_radius) * k_arm_elbow_joint_radius_scale,
                    1e-9);
    }
}

TEST(ArmSocketOutsideTest, IsZeroOnItsProfileCirclesNegativeOnItsAxisAndPositiveAbove) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmSocket const& s : armSockets(suit)) {
            double const j = s.joint_radius_mm;
            V3 const axis = add(s.root, V3{0.0, k_socket_sink_mm, 0.0});
            auto const at = [&](V3 const& p) { return armSocketOutsideMm(s, p[0], p[1], p[2]); };
            for (std::size_t k = 0; k < 3; ++k) {
                double const radius = (k_socket_radius_share[k] * j) + k_socket_radius_extra_mm[k];
                double const depth = k_socket_depth_share[k] * j;
                for (double const t : {0.0, 1.3, 2.9}) {
                    V3 const p = add(axis, V3{radius * std::cos(t), radius * std::sin(t), -depth});
                    EXPECT_NEAR(at(p), 0.0, 1e-9) << suit::name(suit) << " circle " << k;
                }
            }
            EXPECT_LT(at(add(axis, V3{0, 0, -k_socket_depth_share[1] * j})), 0.0);
            EXPECT_GT(at(add(axis, V3{0, 0, j})), 0.0);
            EXPECT_NEAR(at(add(axis, V3{0, 0, 500.0})), 500.0 + (k_socket_depth_share[2] * j), 1e-9)
                << "straight above: the distance to the top axis point";
        }
    }
}

// --- integratedPackPart, packBlendMm, chestBaseOutsideMm ---

TEST(IntegratedPackPartTest, MovesOnlyTheFrontFaceForwardByTheSmallestEvenCountPastTheChest) {
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& body = suitGeometry(suit).body_proportions;
        BodyPart const pack = partOf(buildBody(body), BodyPartKind::k_backpack);
        BodyPart const grown = integratedPackPart(body);
        MilliMeterI32 const delta = 2 * (grown.half_extents.forward - pack.half_extents.forward);
        MilliMeterI32 const least =
            drawnInflation(BodyPartKind::k_chest, body.inflation) + (1 * mm);
        EXPECT_GE(delta, least) << suit::name(suit);
        EXPECT_LT(delta, least + (2 * mm)) << suit::name(suit);
        EXPECT_EQ(delta.numerical_value_in(mm) % 2, 0) << suit::name(suit);
        EXPECT_EQ(grown.a.forward, pack.a.forward + (delta / 2)) << suit::name(suit);
        EXPECT_EQ(grown.a.forward - grown.half_extents.forward,
                  pack.a.forward - pack.half_extents.forward)
            << "back face unchanged";
        BodyPart rest = grown;
        rest.a.forward = pack.a.forward;
        rest.half_extents.forward = pack.half_extents.forward;
        EXPECT_EQ(rest, pack) << suit::name(suit);
        EXPECT_EQ(integratedPackPart(suit), grown) << suit::name(suit);
    }
}

TEST(PackBlendTest, IsTheBlendShareOfTheChestsDrawnInflation) {
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& body = suitGeometry(suit).body_proportions;
        EXPECT_NEAR(
            packBlendMm(suit),
            k_pack_blend_share * toMm(drawnInflation(BodyPartKind::k_chest, body.inflation)),
            1e-12);
    }
}

std::size_t chestIndex(suit::SuitType suit) {
    std::span<BodyPart const> const body = suitBody(suit);
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind == BodyPartKind::k_chest) return i;
    }
    ADD_FAILURE() << "no chest";
    return 0;
}

TEST(ChestBaseOutsideTest, IsASmoothUnionBelowTheMinimumByAtMostAQuarterBlend) {
    for (suit::SuitType const suit : k_suits) {
        BodyPart const pack = integratedPackPart(suit);
        std::size_t const chest = chestIndex(suit);
        double const k = packBlendMm(suit);
        BodyPart const& drawn = suitBody(suit)[chest];
        V3 const lo{toMm(pack.a.right) - 260.0,
                    std::min(toMm(pack.a.forward), toMm(drawn.a.forward)) - 260.0,
                    toMm(pack.a.up) - 300.0};
        int inside = 0;
        for (int ix = 0; ix <= 10; ++ix) {
            for (int iy = 0; iy <= 10; ++iy) {
                for (int iz = 0; iz <= 10; ++iz) {
                    V3 const p = add(lo, V3{52.0 * ix, 60.0 * iy, 60.0 * iz});
                    double const f = undersuitOutsideMm(suit, chest, p[0], p[1], p[2]);
                    double const g = outside(pack, p);
                    double const v = chestBaseOutsideMm(suit, p[0], p[1], p[2]);
                    EXPECT_LE(v, std::min(f, g) + 1e-9) << suit::name(suit);
                    EXPECT_GE(v, std::min(f, g) - (k / 4.0) - 1e-9) << suit::name(suit);
                    if (std::min(f, g) <= 0.0) {
                        ++inside;
                        EXPECT_LE(v, 0.0) << suit::name(suit) << " inside the chest or the pack";
                    }
                    EXPECT_EQ(v, chestBaseOutsideMm(suit, suitGeometry(suit).body_proportions, p[0],
                                                    p[1], p[2]));
                }
            }
        }
        EXPECT_GT(inside, 0) << suit::name(suit);
    }
}

// --- thrusterStalks ---

TEST(ThrusterStalksTest, OnePerOrbInTableOrderFromItsCentreWithTheRadiusShare) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ThrusterStalk> const stalks = thrusterStalks(suit);
        ASSERT_EQ(stalks.size(), pods.size()) << suit::name(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            EXPECT_EQ(stalks[i].pod, i) << suit::name(suit);
            expectNear(toV3(pods[i].center), stalks[i].from, 1e-9, "from");
            EXPECT_DOUBLE_EQ(stalks[i].radius_mm,
                             k_thruster_stalk_radius_share * toMm(pods[i].radius))
                << suit::name(suit) << " " << i;
        }
    }
}

TEST(ThrusterStalksTest, AnchorsFollowTheRole) {
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ThrusterStalk> const stalks = thrusterStalks(suit);
        ASSERT_EQ(stalks.size(), pods.size());
        for (std::size_t i = 0; i < pods.size(); ++i) {
            ThrusterGeometry const& pod = pods[i];
            double const sigma = pod.center.right < 0 * mm ? -1.0 : 1.0;
            double const up = toMm(pod.center.up);
            V3 expected{};
            switch (pod.role) {
                case ThrusterRole::k_shoulder:
                    expected = {sigma * toMm(p.shoulder_half_width), 0.0, toMm(p.shoulder_up)};
                    break;
                case ThrusterRole::k_heel_outer:
                case ThrusterRole::k_heel_inner:
                    expected = {sigma * toMm(p.hip_half_width), toMm(p.foot_forward),
                                toMm(p.inflation) + toMm(p.foot_half.up)};
                    break;
                default:
                    expected = {0.0, 0.0, up};
                    break;
            }
            SCOPED_TRACE(std::string(suit::name(suit)) + " pod " + std::to_string(i));
            expectNear(expected, stalks[i].to, 1e-9, "to");
        }
    }
}

TEST(ThrusterStalksTest, EveryAnchorLiesStrictlyInsideTheDrawnBody) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterStalk const& s : thrusterStalks(suit)) {
            double best = std::numeric_limits<double>::infinity();
            for (BodyPart const& part : suitBody(suit)) best = std::min(best, outside(part, s.to));
            EXPECT_LT(best, 0.0) << suit::name(suit) << " pod " << s.pod;
        }
    }
}

TEST(ThrusterStalksTest, AHeelStalksAnchorLiesInsideTheDrawnFootOfItsSide) {
    int heels = 0;
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterStalk const& s : thrusterStalks(suit)) {
            ThrusterGeometry const& pod = suitThrusters(suit)[s.pod];
            if (!isHeelThruster(pod.role)) continue;
            ++heels;
            BodySide const side =
                pod.side == ThrusterSide::k_left ? BodySide::k_left : BodySide::k_right;
            int feet = 0;
            for (BodyPart const& part : suitBody(suit)) {
                if (part.kind != BodyPartKind::k_foot || part.side != side) continue;
                ++feet;
                EXPECT_LT(outside(part, s.to), 0.0) << suit::name(suit) << " pod " << s.pod;
            }
            EXPECT_EQ(feet, 1) << suit::name(suit);
        }
    }
    EXPECT_GT(heels, 0);
}

TEST(ThrusterStalksTest, MirrorPairsGiveMirroredStalks) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterStalk> const stalks = thrusterStalks(suit);
        for (std::size_t q = 0; q + 1 < stalks.size(); q += 2) {
            expectNear(mirror(stalks[q + 1].from), stalks[q].from, 1e-9, "from");
            expectNear(mirror(stalks[q + 1].to), stalks[q].to, 1e-9, "to");
            EXPECT_EQ(stalks[q].radius_mm, stalks[q + 1].radius_mm) << suit::name(suit);
        }
    }
}

}  // namespace
}  // namespace unbound
