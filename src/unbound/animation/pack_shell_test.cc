#include "src/unbound/animation/pack_shell.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                                suit::SuitType::k_heavy};

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
double mmOf(Length v) { return v.numerical_value_in(mm); }

V centerOf(ThrusterGeometry const& pod) {
    return {mmOf(pod.center.right), mmOf(pod.center.forward), mmOf(pod.center.up)};
}
V vecOf(std::array<double, 3> const& a) { return {a[0], a[1], a[2]}; }

bool isChestMain(ThrusterGeometry const& pod) {
    return thrusterBone(pod) == Bone::k_chest &&
           (pod.role == ThrusterRole::k_main_lower || pod.role == ThrusterRole::k_main_upper ||
            pod.role == ThrusterRole::k_main_lower_outer || pod.role == ThrusterRole::k_main_rear);
}

double bottomOf(BodyPart const& p) { return mmOf(p.a.up) - mmOf(p.half_extents.up); }
double topOf(BodyPart const& p) { return mmOf(p.a.up) + mmOf(p.half_extents.up); }

// One ray of an allowed jet of a chest orb: outlet, unit direction, orb radius.
struct JetRay {
    V outlet;
    V dir;
    double radius;
};

std::vector<JetRay> chestJetRays(suit::SuitType suit) {
    std::vector<JetRay> rays;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != Bone::k_chest) continue;
        U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
        double const r = mmOf(pod.radius);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if ((forbidden & (U32{1} << k)) != 0) continue;
            V const d = thrusterJetDirection(k, pod.side);
            rays.push_back({centerOf(pod) + (d * (k_pod_outlet_depth_share * r)), d, r});
        }
    }
    return rays;
}

double flameCutRadius(double orb_radius) {
    return (k_pod_outlet_radius_share * orb_radius) + k_pack_carve_extra_mm;
}

double capsuleMm(V const& p, V const& a, V const& b, double r) {
    V const ab = b - a;
    double const len2 = dot(ab, ab);
    double t = len2 > 0.0 ? dot(p - a, ab) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    return magnitude(p - (a + (ab * t))) - r;
}

// A grid over `bounds` grown by `pad` on every side, `n` samples per axis.
template <class F>
void forGrid(PackBounds const& bounds, double pad, int n, F&& f) {
    for (int i = 0; i <= n; ++i) {
        for (int j = 0; j <= n; ++j) {
            for (int k = 0; k <= n; ++k) {
                auto at = [&](int axis, int s) {
                    double const lo = bounds.low[axis] - pad;
                    double const hi = bounds.high[axis] + pad;
                    return lo + ((hi - lo) * s / n);
                };
                f(V{at(0, i), at(1, j), at(2, k)});
            }
        }
    }
}

// --- packSpinePart ---

TEST(PackSpinePartTest, KeepsTheIntegratedPacksTopRearFrontAndWidths) {
    for (suit::SuitType const suit : k_suits) {
        BodyPart const spine = packSpinePart(suit);
        BodyPart const pack = integratedPackPart(suit);
        BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
        EXPECT_EQ(spine.kind, pack.kind) << suit::name(suit);
        EXPECT_EQ(spine.shape, pack.shape) << suit::name(suit);
        EXPECT_DOUBLE_EQ(topOf(spine), topOf(pack)) << suit::name(suit);
        EXPECT_EQ(spine.a.forward, pack.a.forward) << suit::name(suit);
        EXPECT_EQ(spine.a.right, pack.a.right) << suit::name(suit);
        EXPECT_EQ(spine.half_extents.forward, pack.half_extents.forward) << suit::name(suit);
        EXPECT_EQ(spine.a.forward - spine.half_extents.forward, land.backpack_rear)
            << suit::name(suit);
        EXPECT_EQ(spine.half_extents.right, pack.half_extents.right) << suit::name(suit);
        EXPECT_EQ(spine.taper_bottom_half_right, pack.taper_bottom_half_right) << suit::name(suit);
    }
}

TEST(PackSpinePartTest, TheBottomSitsOnTheLowestChestMainWithinTwoMillimetres) {
    for (suit::SuitType const suit : k_suits) {
        BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
        std::optional<double> lowest;
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            if (!isChestMain(pod)) continue;
            lowest = lowest.has_value() ? std::min(*lowest, centerOf(pod).z) : centerOf(pod).z;
        }
        double const target = lowest.value_or(mmOf(land.backpack_bottom));
        double const bottom = bottomOf(packSpinePart(suit));
        EXPECT_LE(bottom, target) << suit::name(suit);
        EXPECT_GT(bottom, target - 2.0) << suit::name(suit);
    }
}

TEST(PackSpinePartTest, ThePackIsLoweredToOrRaisedToItsLowestChestMain) {
    std::size_t lowered = 0;
    std::size_t raised = 0;
    for (suit::SuitType const suit : k_suits) {
        BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
        double lowest = std::numeric_limits<double>::infinity();
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            if (isChestMain(pod)) lowest = std::min(lowest, centerOf(pod).z);
        }
        double const pack_bottom = mmOf(land.backpack_bottom);
        double const bottom = bottomOf(packSpinePart(suit));
        if (lowest < pack_bottom) {
            ++lowered;
            EXPECT_LT(bottom, pack_bottom) << suit::name(suit);
        } else if (lowest > pack_bottom + 2.0) {
            ++raised;
            EXPECT_GT(bottom, pack_bottom) << suit::name(suit);
        }
    }
    EXPECT_GT(lowered, 0U) << "a pack lowered to its mains is exercised";
    EXPECT_GT(raised, 0U) << "a pack raised to its mains is exercised";
}

// --- packBrackets ---

TEST(PackBracketsTest, OnePerShoulderOrbInPodOrderAtTheOrbWithTheStalkRadius) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<std::size_t> shoulders;
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].role == ThrusterRole::k_shoulder) shoulders.push_back(i);
        }
        std::vector<PackBracket> const brackets = packBrackets(suit);
        ASSERT_EQ(brackets.size(), shoulders.size()) << suit::name(suit);
        for (std::size_t b = 0; b < brackets.size(); ++b) {
            PackBracket const& br = brackets[b];
            ThrusterGeometry const& pod = pods[shoulders[b]];
            EXPECT_EQ(br.pod, shoulders[b]) << suit::name(suit);
            V const c = centerOf(pod);
            EXPECT_DOUBLE_EQ(br.orb[0], c.x);
            EXPECT_DOUBLE_EQ(br.orb[1], c.y);
            EXPECT_DOUBLE_EQ(br.orb[2], c.z);
            EXPECT_DOUBLE_EQ(br.radius_mm, k_thruster_stalk_radius_share * mmOf(pod.radius));
            EXPECT_DOUBLE_EQ(br.elbow[1], br.orb[1]) << "the level arm keeps the orb's depth";
            EXPECT_DOUBLE_EQ(br.elbow[2], br.orb[2]) << "the level arm keeps the orb's height";
            EXPECT_LT(std::abs(br.elbow[0]), std::abs(br.orb[0])) << "the arm runs inward";
        }
    }
}

TEST(PackBracketsTest, MirrorPairsGiveMirroredBrackets) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<PackBracket> const brackets = packBrackets(suit);
        for (PackBracket const& a : brackets) {
            for (PackBracket const& b : brackets) {
                if (b.pod != (a.pod ^ std::size_t{1})) continue;
                for (auto const& [pa, pb] :
                     {std::pair{a.orb, b.orb}, std::pair{a.elbow, b.elbow},
                      std::pair{a.knee, b.knee}, std::pair{a.foot, b.foot}}) {
                    EXPECT_DOUBLE_EQ(pa[0], -pb[0]) << suit::name(suit);
                    EXPECT_DOUBLE_EQ(pa[1], pb[1]) << suit::name(suit);
                    EXPECT_DOUBLE_EQ(pa[2], pb[2]) << suit::name(suit);
                }
                EXPECT_DOUBLE_EQ(a.radius_mm, b.radius_mm);
            }
        }
    }
}

TEST(PackBracketsTest, TheElbowClearsTheOrbSilhouetteOrTheArmRootOnItsSide) {
    std::size_t silhouette = 0;
    std::size_t arm = 0;
    for (suit::SuitType const suit : k_suits) {
        SuitGeometry const& geo = suitGeometry(suit);
        std::vector<ArmSocket> const sockets = armSockets(suit);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (PackBracket const& b : packBrackets(suit)) {
            double const sigma = b.orb[0] < 0.0 ? -1.0 : 1.0;
            double const radius = mmOf(pods[b.pod].radius);
            double const rs = b.radius_mm;
            double x_arm = 0.0;
            for (std::size_t s = 0; s < sockets.size(); ++s) {
                if (sigma * sockets[s].root[0] <= 0.0) continue;
                double const a = s == 0 ? mmOf(geo.arm.segment_radius)
                                        : mmOf(geo.carriers.large_arm.segment_radius);
                x_arm = std::max(x_arm, std::abs(sockets[s].root[0]) + a + rs + k_pack_clear_mm);
            }
            double const x_orb = std::abs(b.orb[0]) - (radius + rs + k_pack_clear_mm);
            (x_arm > x_orb ? arm : silhouette) += 1;
            EXPECT_NEAR(b.elbow[0], sigma * std::max(x_orb, x_arm), 1e-9)
                << suit::name(suit) << " pod " << b.pod;
        }
    }
    EXPECT_GT(silhouette, 0U) << "the orb-silhouette branch is exercised";
    EXPECT_GT(arm, 0U) << "the arm-root branch is exercised";
}

TEST(PackBracketsTest, TheFootSitsUnderThePackTopCornerInsideTheSpine) {
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        BodyPart const spine = packSpinePart(suit);
        for (PackBracket const& b : packBrackets(suit)) {
            double const sigma = b.orb[0] < 0.0 ? -1.0 : 1.0;
            double const rs = b.radius_mm;
            EXPECT_NEAR(b.foot[0], sigma * (mmOf(p.backpack_top_half_right) - rs), 1e-9);
            EXPECT_NEAR(b.foot[1], mmOf(land.backpack_rear) + (2.0 * rs), 1e-9);
            EXPECT_NEAR(b.foot[2], mmOf(land.backpack_top) - rs, 1e-9);
            EXPECT_LT(bodyPartOutsideMm(spine, b.foot[0], b.foot[1], b.foot[2]), 0.0)
                << suit::name(suit) << " pod " << b.pod;
        }
    }
}

TEST(PackBracketsTest, TheKneeIsTheElbowWithoutAnArmRootElseBelowItAtTheFootsDepth) {
    std::size_t dropped = 0;
    for (suit::SuitType const suit : k_suits) {
        SuitGeometry const& geo = suitGeometry(suit);
        std::vector<ArmSocket> const sockets = armSockets(suit);
        for (PackBracket const& b : packBrackets(suit)) {
            double const sigma = b.orb[0] < 0.0 ? -1.0 : 1.0;
            double u_arm = std::numeric_limits<double>::infinity();
            for (std::size_t s = 0; s < sockets.size(); ++s) {
                if (sigma * sockets[s].root[0] <= 0.0) continue;
                double const a = s == 0 ? mmOf(geo.arm.segment_radius)
                                        : mmOf(geo.carriers.large_arm.segment_radius);
                u_arm = std::min(u_arm, sockets[s].root[2] - (a + b.radius_mm + k_pack_clear_mm));
            }
            if (std::isinf(u_arm)) {
                EXPECT_EQ(b.knee, b.elbow) << suit::name(suit) << " pod " << b.pod;
                continue;
            }
            ++dropped;
            EXPECT_DOUBLE_EQ(b.knee[0], b.elbow[0]) << suit::name(suit);
            EXPECT_DOUBLE_EQ(b.knee[1], b.foot[1]) << suit::name(suit);
            EXPECT_NEAR(b.knee[2], std::min(b.orb[2], u_arm), 1e-9) << suit::name(suit);
        }
    }
    EXPECT_GT(dropped, 0U) << "the arm-root knee is exercised";
}

// --- packBodyOutsideMm ---

TEST(PackBodyOutsideTest, IsMirrorSymmetricExactly) {
    for (suit::SuitType const suit : k_suits) {
        forGrid(packShellBounds(suit), 10.0, 14, [&](V const& p) {
            EXPECT_EQ(packBodyOutsideMm(suit, p.x, p.y, p.z),
                      packBodyOutsideMm(suit, -p.x, p.y, p.z))
                << suit::name(suit);
        });
    }
}

TEST(PackBodyOutsideTest, NeverFallsBelowMinusTheShellThickness) {
    for (suit::SuitType const suit : k_suits) {
        forGrid(packShellBounds(suit), 0.0, 20, [&](V const& p) {
            EXPECT_GE(packBodyOutsideMm(suit, p.x, p.y, p.z), -k_pack_shell_mm) << suit::name(suit);
        });
    }
}

TEST(PackBodyOutsideTest, TheOutletOfEveryAllowedChestJetLiesOutsideByTheColumn) {
    for (suit::SuitType const suit : k_suits) {
        for (JetRay const& ray : chestJetRays(suit)) {
            double const column = (k_pod_outlet_radius_share * ray.radius) +
                                  mmOf(k_thruster_exhaust_margin) + k_pack_carve_extra_mm;
            EXPECT_GE(packBodyOutsideMm(suit, ray.outlet.x, ray.outlet.y, ray.outlet.z),
                      column - 1e-9)
                << suit::name(suit);
        }
    }
}

TEST(PackBodyOutsideTest, EverySocketCupBottomIsBuriedInTheYokeTheIntegratedPackOrTheBody) {
    for (suit::SuitType const suit : k_suits) {
        BodyPart yoke{};
        for (BodyPart const& part : suitBody(suit)) {
            if (part.kind == BodyPartKind::k_yoke) yoke = part;
        }
        BodyPart const pack = integratedPackPart(suit);
        for (ArmSocket const& s : armSockets(suit)) {
            V const bottom{s.root[0], s.root[1] + k_socket_sink_mm,
                           s.root[2] - (k_socket_depth_share[0] * s.joint_radius_mm)};
            bool const buried = bodyPartOutsideMm(yoke, bottom.x, bottom.y, bottom.z) < 0.0 ||
                                bodyPartOutsideMm(pack, bottom.x, bottom.y, bottom.z) < 0.0 ||
                                packBodyOutsideMm(suit, bottom.x, bottom.y, bottom.z) < 0.0;
            EXPECT_TRUE(buried) << suit::name(suit);
        }
    }
}

TEST(PackShellOutsideTest, NoPointNearAStowSolidIsInsideTheShell) {
    double const gap = mmOf(k_stow_gap) - 1.0;
    for (suit::SuitType const suit : k_suits) {
        std::size_t checked = 0;
        for (ArmLayoutStow const& stow : armLayoutStows(suit)) {
            for (std::size_t s = 0; s < stow.solid_count; ++s) {
                WeaponBoxPose const& box = stow.solids[s];
                V const c{mmOf(box.center.x), mmOf(box.center.y), mmOf(box.center.z)};
                std::array<V, 3> const axes{box.right, box.up, box.forward};
                std::array<double, 3> const half{mmOf(box.half_extents.x), mmOf(box.half_extents.y),
                                                 mmOf(box.half_extents.z)};
                // A 9 x 9 grid on every face of the box; each grid point `q` is moved `gap` out
                // along every normal of its normal cone (the face normal inside a face, a sweep
                // between the two face normals on an edge, over the octant at a corner), so each
                // sample lies exactly `gap` from the box (its Euclidean offset surface).
                for (int axis = 0; axis < 3; ++axis) {
                    int const u = (axis + 1) % 3;
                    int const v = (axis + 2) % 3;
                    for (double const side : {-1.0, 1.0}) {
                        for (int i = 0; i <= 8; ++i) {
                            for (int j = 0; j <= 8; ++j) {
                                std::array<double, 3> local{};
                                local[axis] = side;
                                local[u] = (i / 4.0) - 1.0;
                                local[v] = (j / 4.0) - 1.0;
                                V q = c;
                                for (int k = 0; k < 3; ++k)
                                    q = q + (axes[k] * (local[k] * half[k]));
                                // Weights 0, 0.5, 1 on each extreme axis, the face axis never 0.
                                for (int wu = 0; wu <= 2; ++wu) {
                                    for (int wv = 0; wv <= 2; ++wv) {
                                        bool const eu = std::abs(local[u]) == 1.0;
                                        bool const ev = std::abs(local[v]) == 1.0;
                                        if ((!eu && wu > 0) || (!ev && wv > 0)) continue;
                                        V n = axes[axis] * side;
                                        n = n + (axes[u] * (local[u] * wu / 2.0));
                                        n = n + (axes[v] * (local[v] * wv / 2.0));
                                        V const p = q + (normalized(n) * gap);
                                        ASSERT_NEAR(weaponBoxOutsideMm(box, p), gap, 1e-6)
                                            << "the sample is on the Euclidean offset";
                                        ++checked;
                                        EXPECT_GE(packShellOutsideMm(suit, p.x, p.y, p.z), 0.0)
                                            << suit::name(suit) << " stow solid " << s << " at "
                                            << p.x << ", " << p.y << ", " << p.z;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        EXPECT_GT(checked, 0U) << suit::name(suit);
    }
}

// --- packBracketsOutsideMm ---

TEST(PackBracketsOutsideTest, TheElbowAndFootOfEveryBracketAreInside) {
    for (suit::SuitType const suit : k_suits) {
        for (PackBracket const& b : packBrackets(suit)) {
            EXPECT_LT(packBracketsOutsideMm(suit, b.elbow[0], b.elbow[1], b.elbow[2]), 0.0)
                << suit::name(suit);
            EXPECT_LT(packBracketsOutsideMm(suit, b.knee[0], b.knee[1], b.knee[2]), 0.0)
                << suit::name(suit);
            EXPECT_LT(packBracketsOutsideMm(suit, b.foot[0], b.foot[1], b.foot[2]), 0.0)
                << suit::name(suit);
        }
    }
}

TEST(PackBracketsOutsideTest, NoAllowedChestFlameEntersABracket) {
    for (suit::SuitType const suit : k_suits) {
        for (JetRay const& ray : chestJetRays(suit)) {
            for (double along = 0.0; along <= 3000.0; along += 10.0) {
                V const p = ray.outlet + (ray.dir * along);
                EXPECT_GE(packBracketsOutsideMm(suit, p.x, p.y, p.z),
                          flameCutRadius(ray.radius) - 1e-9)
                    << suit::name(suit) << " along " << along;
            }
        }
    }
}

TEST(PackBracketsOutsideTest, IsMirrorSymmetricExactly) {
    for (suit::SuitType const suit : k_suits) {
        forGrid(packShellBounds(suit), 10.0, 14, [&](V const& p) {
            EXPECT_EQ(packBracketsOutsideMm(suit, p.x, p.y, p.z),
                      packBracketsOutsideMm(suit, -p.x, p.y, p.z))
                << suit::name(suit);
        });
    }
}

TEST(PackBracketsOutsideTest, AFlameRunningPastAnUncutPostStaysClearThroughItsGroove) {
    std::size_t grooved = 0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<PackBracket> const brackets = packBrackets(suit);
        for (JetRay const& ray : chestJetRays(suit)) {
            double const cut = flameCutRadius(ray.radius);
            for (double along = 0.0; along <= 3000.0; along += 5.0) {
                V const p = ray.outlet + (ray.dir * along);
                for (PackBracket const& b : brackets) {
                    double const post =
                        std::min(capsuleMm(p, vecOf(b.elbow), vecOf(b.knee), b.radius_mm),
                                 capsuleMm(p, vecOf(b.knee), vecOf(b.foot), b.radius_mm));
                    if (post >= cut) continue;
                    ++grooved;
                    EXPECT_GE(packBracketsOutsideMm(suit, p.x, p.y, p.z), cut - 1e-9)
                        << suit::name(suit) << " along " << along;
                }
            }
        }
    }
    if (grooved == 0) GTEST_SKIP() << "no allowed chest flame passes within reach of a post";
}

// --- packShellOutsideMm ---

TEST(PackShellOutsideTest, LiesWithinAQuarterShellOfTheMinimumOfBodyAndBrackets) {
    double const t = k_pack_shell_mm;
    for (suit::SuitType const suit : k_suits) {
        forGrid(packShellBounds(suit), 5.0, 16, [&](V const& p) {
            double const m = std::min(packBodyOutsideMm(suit, p.x, p.y, p.z),
                                      packBracketsOutsideMm(suit, p.x, p.y, p.z));
            double const v = packShellOutsideMm(suit, p.x, p.y, p.z);
            EXPECT_LE(v, m + 1e-9) << suit::name(suit);
            EXPECT_GE(v, m - (t / 4.0) - 1e-9) << suit::name(suit);
        });
    }
}

TEST(PackShellOutsideTest, NoAllowedChestFlameEntersTheShell) {
    for (suit::SuitType const suit : k_suits) {
        for (JetRay const& ray : chestJetRays(suit)) {
            for (double along = 0.0; along <= 3000.0; along += 10.0) {
                V const p = ray.outlet + (ray.dir * along);
                EXPECT_GE(packShellOutsideMm(suit, p.x, p.y, p.z),
                          flameCutRadius(ray.radius) - 1e-9)
                    << suit::name(suit) << " along " << along;
            }
        }
    }
}

// --- packShellBounds ---

TEST(PackShellBoundsTest, IsOrderedAndMirrorSymmetric) {
    for (suit::SuitType const suit : k_suits) {
        PackBounds const b = packShellBounds(suit);
        for (int axis = 0; axis < 3; ++axis) EXPECT_LE(b.low[axis], b.high[axis]);
        EXPECT_EQ(b.low[0], -b.high[0]) << suit::name(suit);
    }
}

TEST(PackShellBoundsTest, ContainsTheSpineBoxAndEveryBracketsElbowAndFoot) {
    for (suit::SuitType const suit : k_suits) {
        PackBounds const b = packShellBounds(suit);
        auto contains = [&](V const& p) {
            return p.x >= b.low[0] && p.x <= b.high[0] && p.y >= b.low[1] && p.y <= b.high[1] &&
                   p.z >= b.low[2] && p.z <= b.high[2];
        };
        BodyPart const spine = packSpinePart(suit);
        double const half_r =
            std::max(mmOf(spine.half_extents.right), mmOf(spine.taper_bottom_half_right));
        V const a{mmOf(spine.a.right), mmOf(spine.a.forward), mmOf(spine.a.up)};
        V const h{half_r, mmOf(spine.half_extents.forward), mmOf(spine.half_extents.up)};
        EXPECT_TRUE(contains(a - h)) << suit::name(suit);
        EXPECT_TRUE(contains(a + h)) << suit::name(suit);
        for (PackBracket const& br : packBrackets(suit)) {
            EXPECT_TRUE(contains(vecOf(br.elbow))) << suit::name(suit);
            EXPECT_TRUE(contains(vecOf(br.knee))) << suit::name(suit);
            EXPECT_TRUE(contains(vecOf(br.foot))) << suit::name(suit);
        }
    }
}

TEST(PackShellBoundsTest, NothingJustOutsideTheBoundsIsInsideAnyOfTheThreeSolids) {
    for (suit::SuitType const suit : k_suits) {
        PackBounds const b = packShellBounds(suit);
        for (int axis = 0; axis < 3; ++axis) {
            int const u = (axis + 1) % 3;
            int const v = (axis + 2) % 3;
            for (int side = 0; side < 2; ++side) {
                for (int i = 0; i <= 10; ++i) {
                    for (int j = 0; j <= 10; ++j) {
                        std::array<double, 3> q{};
                        q[axis] = side == 0 ? b.low[axis] - 0.5 : b.high[axis] + 0.5;
                        q[u] = b.low[u] + ((b.high[u] - b.low[u]) * i / 10.0);
                        q[v] = b.low[v] + ((b.high[v] - b.low[v]) * j / 10.0);
                        EXPECT_GE(packShellOutsideMm(suit, q[0], q[1], q[2]), 0.0);
                        EXPECT_GE(packBodyOutsideMm(suit, q[0], q[1], q[2]), 0.0);
                        EXPECT_GE(packBracketsOutsideMm(suit, q[0], q[1], q[2]), 0.0);
                    }
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
