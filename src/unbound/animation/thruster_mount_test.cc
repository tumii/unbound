// thruster_mount.hpp (PLAN-compact-pods Design §Mounts): the mounts of the rows and of hand-made
// candidates (count, order, kinds, the yoked strut and fork, the pan-only anchor and boss rule,
// mirror symmetry), the firing jet directions, the static mount solid, the yoke solid and its
// bound, the arm sockets, the integrated pack and the chest base, from the header's Doxygen.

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
#include <vector>

#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound {
namespace {

using V3 = std::array<double, 3>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
MilliMeterF64 const k_len = 3000.0 * mm;

double toMm(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
V3 toV3(FrameOffsetMm const& o) { return {toMm(o.right), toMm(o.forward), toMm(o.up)}; }
V3 add(V3 const& a, V3 const& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 scale(V3 const& a, double s) { return {a[0] * s, a[1] * s, a[2] * s}; }
double dotV(V3 const& a, V3 const& b) { return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]); }
double norm(V3 const& a) { return std::sqrt(dotV(a, a)); }
V3 unit(V3 const& a) { return scale(a, 1.0 / norm(a)); }
V3 crossV(V3 const& a, V3 const& b) {
    return {(a[1] * b[2]) - (a[2] * b[1]), (a[2] * b[0]) - (a[0] * b[2]),
            (a[0] * b[1]) - (a[1] * b[0])};
}
V3 mirror(V3 const& a) { return {-a[0], a[1], a[2]}; }
V3 fromVec(Vec3<double> const& v) { return {v.x, v.y, v.z}; }
Vec3<double> toVec(V3 const& a) { return {a[0], a[1], a[2]}; }

void expectNear(V3 const& expected, V3 const& actual, double tol, char const* what) {
    for (std::size_t k = 0; k < 3; ++k)
        EXPECT_NEAR(expected[k], actual[k], tol) << what << " " << k;
}

double outside(BodyPart const& part, V3 const& p) {
    return bodyPartOutsideMm(part, p[0], p[1], p[2]);
}

double segmentDistance(V3 const& p, V3 const& a, V3 const& b) {
    V3 const ab = sub(b, a);
    double const t = std::clamp(dotV(sub(p, a), ab) / dotV(ab, ab), 0.0, 1.0);
    return norm(sub(p, add(a, scale(ab, t))));
}

/// \brief The connector capsule's signed distance, +infinity without a connector.
double capsuleMm(ThrusterMount const& m, V3 const& p) {
    if (!m.connector) return std::numeric_limits<double>::infinity();
    return segmentDistance(p, (*m.connector)[0], (*m.connector)[1]) - m.connector_radius_mm;
}

double mountAt(ThrusterMount const& m, V3 const& p) { return mountOutsideMm(m, p[0], p[1], p[2]); }

/// \brief A unit vector orthogonal to unit `a`.
V3 perpendicular(V3 const& a) {
    V3 const ref = std::fabs(a[2]) < 0.9 ? V3{0.0, 0.0, 1.0} : V3{1.0, 0.0, 0.0};
    return unit(crossV(a, ref));
}

std::span<ThrusterGeometry const> podsOf(ThrusterCandidate const& c,
                                         std::array<ThrusterGeometry, k_max_thrusters> const& all) {
    return std::span<ThrusterGeometry const>(all).first(thrusterEntries(c.layout));
}

BodyPart const& partOf(std::array<BodyPart, k_body_part_max> const& body, BodyPartKind kind,
                       BodySide side = BodySide::k_center) {
    for (BodyPart const& part : body) {
        if (part.kind == kind && part.side == side) return part;
    }
    ADD_FAILURE() << "no part " << static_cast<int>(kind);
    return body[0];
}

/// \brief The candidates every model test runs on: the rows, the rows with no pans, and a
///   hand-moved candidate (every main twin 12 mm further back, no pans).
std::vector<ThrusterCandidate> candidatesOf(suit::SuitType suit) {
    std::vector<ThrusterCandidate> out;
    ThrusterCandidate const row = suitThrusterCandidate(suit);
    out.push_back(row);
    ThrusterCandidate bare = row;
    bare.mounts.pan_deg = {};
    out.push_back(bare);
    ThrusterCandidate moved = bare;
    for (std::size_t q = 0; q < moved.layout.pair_count; ++q) {
        if (thrusterMountKind(moved.layout.right[q].role) == ThrusterMountKind::k_pan_only &&
            thrusterBone(derivedThrusters(moved.layout)[(2 * q) + 1]) == Bone::k_chest) {
            moved.layout.right[q].center.forward -= 12 * mm;
        }
    }
    out.push_back(moved);
    return out;
}

// --- suitThrusterCandidate ---

TEST(SuitThrusterCandidateTest, IsTheRowsBodyLayoutAndPanRow) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterCandidate const c = suitThrusterCandidate(suit);
        SuitGeometryInputs const& in = k_suit_geometry_inputs[toUnderlying(suit)];
        EXPECT_EQ(c.body.backpack_bottom_up, in.body_proportions.backpack_bottom_up);
        EXPECT_EQ(c.body.backpack_bottom_half_right,
                  in.body_proportions.backpack_bottom_half_right);
        EXPECT_EQ(c.layout.pair_count, in.thrusters.pair_count);
        EXPECT_EQ(c.layout.pod_radius, in.thrusters.pod_radius);
        EXPECT_EQ(c.layout.right, in.thrusters.right);
        EXPECT_EQ(c.mounts, k_thruster_mount_rows[toUnderlying(suit)]);
    }
}

// --- thrusterMounts: count, order, kinds, mirror ---

TEST(ThrusterMountsTest, OneMountPerPodInPodOrderCentredOnItsOrb) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCandidate const& c : candidatesOf(suit)) {
            std::vector<ThrusterMount> const m = thrusterMounts(suit, c, k_len);
            auto const pods = derivedThrusters(c.layout);
            ASSERT_EQ(m.size(), thrusterEntries(c.layout)) << suit::name(suit);
            for (std::size_t i = 0; i < m.size(); ++i) {
                EXPECT_EQ(m[i].pod, i);
                expectNear(toV3(pods[i].center), m[i].center, 1e-9, "centre");
                EXPECT_EQ(m[i].kind, thrusterMountKind(pods[i].role)) << i;
                EXPECT_NEAR(norm(m[i].axis), 1.0, 1e-9) << i;
            }
        }
    }
}

TEST(ThrusterMountsTest, TheTableOverloadIsTheTablesCandidate) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterMount> const a = thrusterMounts(suit, k_len);
        std::vector<ThrusterMount> const b =
            thrusterMounts(suit, suitThrusterCandidate(suit), k_len);
        ASSERT_EQ(a.size(), b.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            EXPECT_EQ(a[i].axis, b[i].axis);
            EXPECT_EQ(a[i].anchor, b[i].anchor);
            EXPECT_EQ(a[i].connector, b[i].connector);
            EXPECT_EQ(a[i].pan_deg, b[i].pan_deg);
        }
    }
}

TEST(ThrusterMountsTest, ALeftMountIsItsRightTwinsMirrored) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCandidate const& c : candidatesOf(suit)) {
            std::vector<ThrusterMount> const m = thrusterMounts(suit, c, k_len);
            for (std::size_t q = 0; (2 * q) + 1 < m.size(); ++q) {
                ThrusterMount const& l = m[2 * q];
                ThrusterMount const& r = m[(2 * q) + 1];
                EXPECT_EQ(l.kind, r.kind);
                expectNear(mirror(r.center), l.center, 1e-9, "centre");
                expectNear(mirror(r.axis), l.axis, 1e-9, "axis");
                expectNear(mirror(r.anchor), l.anchor, 1e-9, "anchor");
                EXPECT_EQ(l.pan_deg, r.pan_deg);
                EXPECT_EQ(l.pan_inner_mm, r.pan_inner_mm);
                EXPECT_EQ(l.pan_thickness_mm, r.pan_thickness_mm);
                EXPECT_EQ(l.connector_radius_mm, r.connector_radius_mm);
                EXPECT_EQ(l.fork_radius_mm, r.fork_radius_mm);
                EXPECT_EQ(l.fork_tube_mm, r.fork_tube_mm);
                ASSERT_EQ(l.connector.has_value(), r.connector.has_value());
                if (l.connector) {
                    expectNear(mirror((*r.connector)[0]), (*l.connector)[0], 1e-9, "from");
                    expectNear(mirror((*r.connector)[1]), (*l.connector)[1], 1e-9, "to");
                }
            }
        }
    }
}

TEST(ThrusterMountsTest, IsDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterMount> const a = thrusterMounts(suit, k_len);
        std::vector<ThrusterMount> const b = thrusterMounts(suit, k_len);
        ASSERT_EQ(a.size(), b.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            EXPECT_EQ(a[i].anchor, b[i].anchor);
            EXPECT_EQ(a[i].axis, b[i].axis);
        }
    }
}

// --- thrusterMounts: yoked ---

TEST(ThrusterMountsTest, AYokedMountHasNoPanAndAStrutFromItsForkApexToItsAnchor) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCandidate const& c : candidatesOf(suit)) {
            std::vector<ThrusterMount> const m = thrusterMounts(suit, c, k_len);
            double const r = toMm(c.layout.pod_radius);
            int yoked = 0;
            for (ThrusterMount const& x : m) {
                if (x.kind != ThrusterMountKind::k_yoked) continue;
                ++yoked;
                EXPECT_EQ(x.pan_deg, 0.0);
                EXPECT_EQ(x.pan_inner_mm, 0.0);
                EXPECT_EQ(x.pan_thickness_mm, 0.0);
                double const rf = r + k_mount_orb_gap_mm + k_mount_fork_tube_mm;
                EXPECT_NEAR(x.fork_radius_mm, rf, 1e-9);
                EXPECT_NEAR(x.fork_tube_mm, k_mount_fork_tube_mm, 1e-9);
                expectNear(unit(sub(x.anchor, x.center)), x.axis, 1e-9, "axis toward the anchor");
                ASSERT_TRUE(x.connector.has_value());
                EXPECT_NEAR(x.connector_radius_mm, k_mount_strut_share * r, 1e-9);
                expectNear(add(x.center, scale(x.axis, rf + k_mount_fork_tube_mm)),
                           (*x.connector)[0], 1e-9, "strut from the fork apex");
                expectNear(x.anchor, (*x.connector)[1], 1e-9, "strut to the anchor");
            }
            EXPECT_GT(yoked, 0) << suit::name(suit);
        }
    }
}

/// \brief The pack's right side edge sample `k` of 64 for proportions `body`.
V3 edgeSample(BodyProportions const& body, int k) {
    BodyLandmarks const land = bodyLandmarks(body);
    V3 const bottom{toMm(body.backpack_bottom_half_right), toMm(land.backpack_forward),
                    toMm(land.backpack_bottom)};
    V3 const top{toMm(body.backpack_top_half_right), toMm(land.backpack_forward),
                 toMm(land.backpack_top)};
    return add(bottom, scale(sub(top, bottom), k / 64.0));
}

double leastJetAngle(V3 const& from, V3 const& p, std::vector<Vec3<double>> const& jets) {
    V3 const u = unit(sub(p, from));
    double least = std::numeric_limits<double>::infinity();
    for (Vec3<double> const& d : jets) {
        least = std::min(least, std::acos(std::clamp(dotV(u, fromVec(d)), -1.0, 1.0)));
    }
    return least;
}

// The strut rule: a hip strut (and a shoulder strut that falls back to it) ends within its radius
// of the pack edge sample that points farthest from every firing jet; a shoulder strut that meets
// the body runs down and inward at its row's angle and is anchored one strut radius into the host.
TEST(ThrusterMountsTest, AYokedStrutFollowsTheEdgeRuleOrTheShoulderRule) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCandidate const& c : candidatesOf(suit)) {
            SCOPED_TRACE(suit::name(suit));
            std::vector<ThrusterMount> const m = thrusterMounts(suit, c, k_len);
            auto const all = derivedThrusters(c.layout);
            std::array<BodyPart, k_body_part_max> const body = buildBody(c.body);
            for (std::size_t i = 1; i < m.size(); i += 2) {
                ThrusterMount const& x = m[i];
                if (x.kind != ThrusterMountKind::k_yoked) continue;
                double const ws = x.connector_radius_mm;
                std::optional<int> chosen;
                for (int k = 0; k <= 64; ++k) {
                    if (std::fabs(norm(sub(edgeSample(c.body, k), x.anchor)) - ws) < 1e-6) {
                        chosen = k;
                        break;
                    }
                }
                ThrusterRole const role = all[i].role;
                if (chosen) {
                    std::vector<Vec3<double>> const jets =
                        thrusterFiringJetDirections(body, podsOf(c, all), i, k_len);
                    if (jets.empty()) continue;
                    double const best = leastJetAngle(x.center, edgeSample(c.body, *chosen), jets);
                    for (int k = 0; k <= 64; ++k) {
                        EXPECT_LE(leastJetAngle(x.center, edgeSample(c.body, k), jets), best + 1e-9)
                            << "pod " << i << " sample " << k << " beats the chosen " << *chosen;
                    }
                    continue;
                }
                ASSERT_EQ(role, ThrusterRole::k_shoulder)
                    << "pod " << i << ": a hip strut must end at a pack edge sample";
                std::size_t const q = i / 2;
                double const phi = c.mounts.strut_deg[q] * std::numbers::pi / 180.0;
                EXPECT_LT(x.axis[0], 0.0) << "inward";
                EXPECT_NEAR(x.axis[2] * std::cos(phi), x.axis[0] * std::sin(phi), 1e-9)
                    << "down at the row's angle in the back view";
                V3 const p = sub(x.anchor, scale(x.axis, ws));
                double const host = std::min({outside(partOf(body, BodyPartKind::k_backpack), p),
                                              outside(partOf(body, BodyPartKind::k_chest), p),
                                              outside(partOf(body, BodyPartKind::k_yoke), p)});
                EXPECT_LE(host, 1e-9) << "pod " << i << " strut end on its host";
                V3 const before = sub(p, x.axis);
                double const host_before =
                    std::min({outside(partOf(body, BodyPartKind::k_backpack), before),
                              outside(partOf(body, BodyPartKind::k_chest), before),
                              outside(partOf(body, BodyPartKind::k_yoke), before)});
                EXPECT_GT(host_before, 0.0) << "pod " << i << " the first point that meets it";
            }
        }
    }
}

// --- thrusterMounts: pan-only ---

TEST(ThrusterMountsTest, APanOnlyMountSitsInItsPanAndHasABossExactlyPerItsRule) {
    for (suit::SuitType const suit : k_suits) {
        double const t = toMm(armorLayout(suit).plate_thickness);
        for (ThrusterCandidate const& c : candidatesOf(suit)) {
            SCOPED_TRACE(suit::name(suit));
            std::vector<ThrusterMount> const m = thrusterMounts(suit, c, k_len);
            auto const all = derivedThrusters(c.layout);
            std::array<BodyPart, k_body_part_max> const body = buildBody(c.body);
            double const r = toMm(c.layout.pod_radius);
            double const rp = r + k_mount_pan_only_gap_mm;
            for (std::size_t i = 0; i < m.size(); ++i) {
                ThrusterMount const& x = m[i];
                if (x.kind != ThrusterMountKind::k_pan_only) continue;
                bool const ankle = thrusterBone(all[i]) != Bone::k_chest;
                BodyPart const& host =
                    ankle ? partOf(body, BodyPartKind::k_shin,
                                   all[i].side == ThrusterSide::k_left ? BodySide::k_left
                                                                       : BodySide::k_right)
                          : partOf(body, BodyPartKind::k_backpack);
                double const d = outside(host, x.center);
                EXPECT_NEAR(norm(sub(x.anchor, x.center)), std::fabs(d + 2.0), 1e-3) << i;
                EXPECT_LT(outside(host, x.anchor), 0.0) << i << " anchor inside the host";
                EXPECT_NEAR(x.pan_inner_mm, rp, 1e-9) << i;
                EXPECT_NEAR(x.pan_thickness_mm, t, 1e-9) << i;
                EXPECT_EQ(x.pan_deg, static_cast<double>(c.mounts.pan_deg[i / 2])) << i;
                EXPECT_EQ(x.fork_radius_mm, 0.0) << i;
                EXPECT_EQ(x.fork_tube_mm, 0.0) << i;
                double const reach = norm(sub(x.anchor, x.center));
                bool const boss = d > 0.0 && (x.pan_deg > 0.0 ? reach > rp + t - 2.0 : true);
                ASSERT_EQ(x.connector.has_value(), boss) << i << " d " << d << " reach " << reach;
                if (!boss) {
                    EXPECT_EQ(x.connector_radius_mm, 0.0) << i;
                    continue;
                }
                EXPECT_NEAR(x.connector_radius_mm, k_mount_boss_share * r, 1e-9) << i;
                double const start = x.pan_deg > 0.0 ? rp + (t / 2.0) : r / 2.0;
                expectNear(add(x.center, scale(x.axis, start)), (*x.connector)[0], 1e-9,
                           "boss from");
                expectNear(x.anchor, (*x.connector)[1], 1e-9, "boss to");
            }
        }
    }
}

// --- A7: every connector ends inside its host ---

/// \brief Whether `kind` is one of the hosts the shoulder ray may meet (the pack, the chest, the
///   neck yoke).
bool shoulderHost(BodyPartKind kind) {
    return kind == BodyPartKind::k_backpack || kind == BodyPartKind::k_chest ||
           kind == BodyPartKind::k_yoke;
}

// `host_kind` names the part the anchor sits in (a hip strut and every main boss in the pack, a
// shoulder strut in the pack, the chest or the neck yoke, an ankle boss in its own shin), and the
// anchor, which is where the connector ends, lies inside that part of `buildBody(c.body)`; a pack
// anchor so lies inside the integrated pack too (PLAN-compact-pods A7).
TEST(ThrusterMountsTest, EveryAnchorAndConnectorEndLiesInsideItsHost) {
    int connectors = 0;
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCandidate const& c : candidatesOf(suit)) {
            SCOPED_TRACE(suit::name(suit));
            std::vector<ThrusterMount> const m = thrusterMounts(suit, c, k_len);
            auto const all = derivedThrusters(c.layout);
            std::array<BodyPart, k_body_part_max> const body = buildBody(c.body);
            BodyPart const pack = integratedPackPart(c.body);
            for (std::size_t i = 0; i < m.size(); ++i) {
                ThrusterMount const& x = m[i];
                ThrusterRole const role = all[i].role;
                bool const ankle = thrusterBone(all[i]) != Bone::k_chest;
                if (role == ThrusterRole::k_shoulder) {
                    EXPECT_TRUE(shoulderHost(x.host_kind)) << i;
                } else if (ankle) {
                    EXPECT_EQ(x.host_kind, BodyPartKind::k_shin) << i;
                } else {
                    EXPECT_EQ(x.host_kind, BodyPartKind::k_backpack) << i;
                }
                BodySide const side = x.host_kind != BodyPartKind::k_shin   ? BodySide::k_center
                                      : all[i].side == ThrusterSide::k_left ? BodySide::k_left
                                                                            : BodySide::k_right;
                BodyPart const& host = partOf(body, x.host_kind, side);
                EXPECT_LT(outside(host, x.anchor), 0.0) << "pod " << i << " anchor in its host";
                if (x.host_kind == BodyPartKind::k_backpack) {
                    EXPECT_LT(outside(pack, x.anchor), 0.0) << "pod " << i << " in the pack";
                }
                if (!x.connector) continue;
                ++connectors;
                EXPECT_LT(outside(host, (*x.connector)[1]), 0.0)
                    << "pod " << i << " connector end in its host";
            }
        }
    }
    EXPECT_GT(connectors, 0);
}

// The bottom of every arm socket's cup (its deepest axis point below the root, on the axis moved
// `k_socket_sink_mm` forward) lies strictly inside the integrated pack (PLAN-compact-pods A7).
TEST(ArmSocketsTest, EverySocketsBottomLiesStrictlyInsideTheIntegratedPack) {
    double const deepest =
        std::max({k_socket_depth_share[0], k_socket_depth_share[1], k_socket_depth_share[2]});
    for (suit::SuitType const suit : k_suits) {
        BodyPart const pack = integratedPackPart(suit);
        for (ArmSocket const& s : armSockets(suit)) {
            V3 const bottom = add(s.root, V3{0.0, k_socket_sink_mm, -deepest * s.joint_radius_mm});
            EXPECT_LT(outside(pack, bottom), 0.0) << suit::name(suit);
            EXPECT_LT(armSocketOutsideMm(s, bottom[0], bottom[1], bottom[2]), 1e-9)
                << "the bottom is on the cup";
        }
    }
}

// --- thrusterFiringJetDirections ---

TEST(ThrusterFiringJetDirectionsTest, WithNoPartsIsEveryAllowedDirectionAscending) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            std::vector<Vec3<double>> const got = thrusterFiringJetDirections({}, pods, i, k_len);
            std::vector<Vec3<double>> want;
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((thrusterForbiddenMask(pods[i].role) >> k) & 1U) continue;
                want.push_back(thrusterJetDirection(k, pods[i].side));
            }
            ASSERT_EQ(got.size(), want.size()) << suit::name(suit) << " pod " << i;
            for (std::size_t k = 0; k < got.size(); ++k) {
                expectNear(fromVec(want[k]), fromVec(got[k]), 0.0, "direction");
            }
        }
    }
}

TEST(ThrusterFiringJetDirectionsTest, KeepsExactlyTheAllowedDirectionsWhoseFlameClearsTheParts) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            std::vector<Vec3<double>> const got =
                thrusterFiringJetDirections(suitBody(suit), pods, i, k_len);
            Vec3<double> const centre{toMm(pods[i].center.right), toMm(pods[i].center.forward),
                                      toMm(pods[i].center.up)};
            std::vector<Vec3<double>> want;
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((thrusterForbiddenMask(pods[i].role) >> k) & 1U) continue;
                Vec3<double> const d = thrusterJetDirection(k, pods[i].side);
                if (flameObstaclePart(suitBody(suit), centre, pods[i].radius, d, k_len)) continue;
                want.push_back(d);
            }
            ASSERT_EQ(got.size(), want.size()) << suit::name(suit) << " pod " << i;
            for (std::size_t k = 0; k < got.size(); ++k) {
                expectNear(fromVec(want[k]), fromVec(got[k]), 0.0, "direction");
            }
        }
    }
}

// --- mountOutsideMm ---

TEST(MountOutsideTest, WithoutAPanItIsTheConnectorCapsule) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterMount const& x : thrusterMounts(suit, k_len)) {
            if (x.pan_deg != 0.0 || !x.connector) continue;
            V3 const a = (*x.connector)[0];
            V3 const b = (*x.connector)[1];
            V3 const mid = scale(add(a, b), 0.5);
            V3 const side = perpendicular(unit(sub(b, a)));
            EXPECT_NEAR(mountAt(x, mid), -x.connector_radius_mm, 1e-9);
            EXPECT_NEAR(mountAt(x, add(mid, scale(side, x.connector_radius_mm))), 0.0, 1e-9);
            EXPECT_NEAR(mountAt(x, add(mid, scale(side, x.connector_radius_mm + 5.0))), 5.0, 1e-9);
            V3 const far = add(b, scale(unit(sub(b, a)), 400.0));
            EXPECT_NEAR(mountAt(x, far), 400.0 - x.connector_radius_mm, 1e-9);
        }
    }
}

TEST(MountOutsideTest, APansShellIsZeroOnItsSpheresAndRimAndNegativeInside) {
    int pans = 0;
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterMount const& x : thrusterMounts(suit, k_len)) {
            if (x.pan_deg <= 0.0) continue;
            ++pans;
            double const beta = x.pan_deg * std::numbers::pi / 180.0;
            V3 const e = perpendicular(x.axis);
            auto const at = [&](double polar, double radius) {
                V3 const dir = add(scale(x.axis, std::cos(polar)), scale(e, std::sin(polar)));
                return add(x.center, scale(dir, radius));
            };
            double const inner = x.pan_inner_mm;
            double const outer = x.pan_inner_mm + x.pan_thickness_mm;
            double const mid = inner + (x.pan_thickness_mm / 2.0);
            for (V3 const& p : {at(beta / 2.0, inner), at(beta / 2.0, outer), at(beta, mid)}) {
                EXPECT_NEAR(mountAt(x, p), std::min(0.0, capsuleMm(x, p)), 1e-9);
            }
            V3 const in = at(beta / 2.0, mid);
            EXPECT_LT(mountAt(x, in), 0.0);
            V3 const past = at(beta + (10.0 * std::numbers::pi / 180.0), mid);
            if (capsuleMm(x, past) > 0.0) EXPECT_GT(mountAt(x, past), 0.0);
            V3 const hollow = at(beta / 2.0, inner / 2.0);
            if (capsuleMm(x, hollow) > 0.0)
                EXPECT_GT(mountAt(x, hollow), 0.0) << "inside the shell";
            V3 const far = add(x.center, scale(x.axis, -3000.0));
            EXPECT_GT(mountAt(x, far), 1000.0);
        }
    }
    EXPECT_GT(pans, 0);
}

TEST(MountOutsideTest, MirroringTheMountAndThePointKeepsTheValue) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterMount> const m = thrusterMounts(suit, k_len);
        for (std::size_t q = 0; (2 * q) + 1 < m.size(); ++q) {
            ThrusterMount const& l = m[2 * q];
            ThrusterMount const& r = m[(2 * q) + 1];
            for (V3 const& offset :
                 {V3{0, 0, 0}, V3{30, -10, 5}, V3{-12, 40, -25}, V3{80, 80, 80}}) {
                V3 const p = add(r.anchor, offset);
                EXPECT_NEAR(mountAt(r, p), mountAt(l, mirror(p)), 1e-9)
                    << suit::name(suit) << " pair " << q;
            }
        }
    }
}

// --- connectorOutsideBallMm ---

double ballAt(ThrusterMount const& m, double ball, V3 const& p) {
    return connectorOutsideBallMm(m, ball, p[0], p[1], p[2]);
}

// Brute force over the half profile: the connector capsule about the axis through the centre is
// the stadium of radius R about [t0, t1] on the axis; the set is that stadium less the open disc of
// radius `ball`. The distance from a point at (t, rho) is the 2D distance to that region.
double bruteBallMm(ThrusterMount const& m, double ball, V3 const& p) {
    V3 const c = m.center;
    double const t0 = dotV(sub((*m.connector)[0], c), m.axis);
    double const t1 = dotV(sub((*m.connector)[1], c), m.axis);
    double const lo = std::min(t0, t1);
    double const hi = std::max(t0, t1);
    double const radius = m.connector_radius_mm;
    double const t = dotV(sub(p, c), m.axis);
    double const rho = norm(sub(sub(p, c), scale(m.axis, t)));
    auto const in_stadium = [&](double a, double b) {
        double const q = std::clamp(a, lo, hi);
        return std::hypot(a - q, b) <= radius + 1e-9;
    };
    if (in_stadium(t, rho) && std::hypot(t, rho) >= ball) return 0.0;
    double best = std::numeric_limits<double>::infinity();
    auto const consider = [&](double a, double b) {
        if (in_stadium(a, b) && std::hypot(a, b) >= ball - 1e-9) {
            best = std::min(best, std::hypot(a - t, b - rho));
        }
    };
    int const n = 200000;
    for (int k = 0; k <= n; ++k) {
        double const u = static_cast<double>(k) / n;
        consider(lo + ((hi - lo) * u), radius);  // the stadium's flat side
        double const th = std::numbers::pi * u;  // its two end caps and the ball's circle
        consider(hi + (radius * std::sin(th)), radius * std::cos(th));
        consider(lo - (radius * std::sin(th)), radius * std::cos(th));
        consider(ball * std::cos(th), ball * std::sin(th));
    }
    return best;
}

TEST(ConnectorOutsideBallTest, IsInfiniteWithoutAConnector) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterMount x : thrusterMounts(suit, k_len)) {
            x.connector.reset();
            x.connector_radius_mm = 0.0;
            EXPECT_TRUE(std::isinf(ballAt(x, 10.0, add(x.center, V3{5, 5, 5}))));
            EXPECT_GT(ballAt(x, 10.0, x.center), 0.0);
        }
    }
}

TEST(ConnectorOutsideBallTest, IsZeroOnTheConnectorOutsideTheBallAndPositiveInsideTheBall) {
    int connectors = 0;
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterMount const& x : thrusterMounts(suit, k_len)) {
            if (!x.connector) continue;
            V3 const host_end = (*x.connector)[1];
            double const ball = norm(sub(host_end, x.center)) / 2.0;
            ++connectors;
            EXPECT_EQ(ballAt(x, ball, host_end), 0.0) << suit::name(suit);
            V3 const inner = add(x.center, scale(x.axis, ball / 2.0));
            EXPECT_GT(ballAt(x, ball, inner), 0.0) << suit::name(suit) << " inside the ball";
        }
    }
    EXPECT_GT(connectors, 0);
}

TEST(ConnectorOutsideBallTest, IsTheExactDistanceToTheConnectorOutsideTheBall) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterMount const& x : thrusterMounts(suit, k_len)) {
            if (!x.connector) continue;
            double const reach = norm(sub((*x.connector)[1], x.center));
            V3 const side = perpendicular(x.axis);
            for (double const ball : {reach * 0.3, reach * 0.7}) {
                for (V3 const& p : {x.center, add(x.center, scale(x.axis, ball * 0.5)),
                                    add(x.center, add(scale(x.axis, ball * 0.9), scale(side, 3.0))),
                                    add(x.center, scale(side, ball + 20.0)),
                                    add((*x.connector)[1], scale(x.axis, 30.0)),
                                    add(x.center, add(scale(x.axis, -20.0), scale(side, 7.0)))}) {
                    double const got = ballAt(x, ball, p);
                    EXPECT_NEAR(got, bruteBallMm(x, ball, p), 1e-2)
                        << suit::name(suit) << " ball " << ball;
                    EXPECT_GE(got, std::max(0.0, capsuleMm(x, p)) - 1e-9) << "capsule bound";
                    EXPECT_GE(got, ball - norm(sub(p, x.center)) - 1e-9) << "ball bound";
                }
            }
        }
    }
}

TEST(ConnectorOutsideBallTest, MirroringTheMountAndThePointKeepsTheValue) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterMount> const m = thrusterMounts(suit, k_len);
        for (std::size_t q = 0; (2 * q) + 1 < m.size(); ++q) {
            ThrusterMount const& l = m[2 * q];
            ThrusterMount const& r = m[(2 * q) + 1];
            if (!r.connector) continue;
            for (V3 const& offset : {V3{0, 0, 0}, V3{30, -10, 5}, V3{-12, 40, -25}}) {
                V3 const p = add(r.center, offset);
                EXPECT_NEAR(ballAt(r, 15.0, p), ballAt(l, 15.0, mirror(p)), 1e-9)
                    << suit::name(suit) << " pair " << q;
            }
        }
    }
}

// --- yokePivotAxis ---

TEST(YokePivotAxisTest, IsTheUnitCrossOfMountAndOrbAxes) {
    V3 const axis = unit({-1.0, 0.2, -0.4});
    V3 const orb = unit({0.1, -0.7, -0.7});
    Vec3<double> const got =
        yokePivotAxis(toVec(axis), toVec(orb), Vec3<double>{0, 0, 1}, Vec3<double>{1, 0, 0});
    expectNear(unit(crossV(axis, orb)), fromVec(got), 1e-12, "pivot");
}

TEST(YokePivotAxisTest, FallsBackToBoneUpThenBoneRightNearParallel) {
    Vec3<double> const up{0, 0, 1};
    Vec3<double> const right{1, 0, 0};
    V3 const axis = unit({-1.0, 0.2, -0.4});
    V3 const nearly = unit(add(axis, scale(perpendicular(axis), 0.02)));
    expectNear(unit(crossV(axis, {0, 0, 1})),
               fromVec(yokePivotAxis(toVec(axis), toVec(nearly), up, right)), 1e-12,
               "cross with bone up");
    V3 const vertical{0.0, 0.0, -1.0};
    expectNear(unit(crossV(vertical, {1, 0, 0})),
               fromVec(yokePivotAxis(toVec(vertical), toVec(vertical), up, right)), 1e-12,
               "cross with bone right");
}

TEST(YokePivotAxisTest, IsUnitAndOrthogonalToTheMountAxisInEveryCase) {
    Vec3<double> const up{0, 0, 1};
    Vec3<double> const right{1, 0, 0};
    for (V3 const& a : {V3{1, 0, 0}, V3{0, 0, 1}, V3{0, 0, -1}, V3{-1, 0.3, -0.5}, V3{0, 1, 0}}) {
        for (V3 const& o :
             {V3{1, 0, 0}, V3{0, 0, 1}, V3{0, -1, -1}, V3{-1, 0.3, -0.5}, V3{0, 1, 0}}) {
            Vec3<double> const p = yokePivotAxis(toVec(unit(a)), toVec(unit(o)), up, right);
            EXPECT_NEAR(norm(fromVec(p)), 1.0, 1e-12);
            EXPECT_NEAR(dotV(fromVec(p), unit(a)), 0.0, 1e-12);
        }
    }
}

// --- yokeOutsideMm, yokeBoundMm ---

/// \brief The yoke's distance carries single-precision rounding (about 5e-7 mm observed).
constexpr double k_yoke_tol = 1e-5;

TEST(YokeOutsideTest, IsTheHalfRingTubeAndThePivotBalls) {
    int yokes = 0;
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterMount const& x : thrusterMounts(suit, k_len)) {
            if (x.kind != ThrusterMountKind::k_yoked) continue;
            ++yokes;
            V3 const pivot = fromVec(yokePivotAxis(toVec(x.axis), Vec3<double>{0, -1, 0},
                                                   Vec3<double>{0, 0, 1}, Vec3<double>{1, 0, 0}));
            double const rf = x.fork_radius_mm;
            double const wf = x.fork_tube_mm;
            auto const at = [&](V3 const& p) {
                return yokeOutsideMm(x, toVec(pivot), p[0], p[1], p[2]);
            };
            EXPECT_NEAR(at(add(x.center, scale(x.axis, rf))), -wf, k_yoke_tol)
                << "on the arc's apex";
            EXPECT_NEAR(at(add(x.center, scale(pivot, rf))), -1.5 * wf, k_yoke_tol) << "pivot ball";
            EXPECT_NEAR(at(add(x.center, scale(pivot, -rf))), -1.5 * wf, k_yoke_tol)
                << "pivot ball";
            EXPECT_NEAR(at(x.center), rf - (1.5 * wf), k_yoke_tol) << "the orb centre";
            EXPECT_NEAR(at(add(x.center, scale(x.axis, -rf))),
                        (rf * std::numbers::sqrt2) - (1.5 * wf), k_yoke_tol)
                << "behind: the arc is a half ring";
            EXPECT_NEAR(yokeBoundMm(x), rf + (1.5 * wf), 1e-12);
            V3 const e = perpendicular(pivot);
            for (int k = 0; k < 24; ++k) {
                double const t = k * std::numbers::pi / 12.0;
                for (V3 const& dir : {add(scale(pivot, std::cos(t)), scale(e, std::sin(t))),
                                      add(scale(x.axis, std::cos(t)), scale(e, std::sin(t)))}) {
                    EXPECT_GT(at(add(x.center, scale(unit(dir), yokeBoundMm(x) + 0.01))), 0.0)
                        << "the bound holds the yoke";
                }
            }
        }
    }
    EXPECT_GT(yokes, 0);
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

}  // namespace
}  // namespace unbound
