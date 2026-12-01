/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// render/thruster_root.hpp against its Doxygen, on every suit, through the public body data: which
// bone each role rides, the main, shoulder and waist rules recomputed from the public ridge, the
// mirror, the trunk clauses and the MERC stilt clauses. Relations only: the suits are re-tuned by
// hand.
#include "src/unbound/render/thruster_root.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/neck_form.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "src/unbound/render/seat_form.hpp"
#include "src/unbound/render/thruster_stalk.hpp"
#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/thruster_slide.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

namespace unbound::render {
namespace {

using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_cos_45 = std::numbers::sqrt2 / 2.0;
// How far a whole-millimetre point may lie from its unrounded rule: half a millimetre per axis.
constexpr double k_rounding_mm = 0.87;

double whole(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
V mmOf(FrameOffsetMm const& p) { return {whole(p.right), whole(p.forward), whole(p.up)}; }

bool isShoulder(ThrusterGeometry const& pod) { return pod.role == ThrusterRole::k_shoulder; }
bool isFoot(ThrusterGeometry const& pod) {
    return pod.role == ThrusterRole::k_heel_outer || pod.role == ThrusterRole::k_heel_inner;
}
bool isMain(ThrusterGeometry const& pod) { return isMainThruster(pod.role); }
bool isRidge(ThrusterGeometry const& pod) { return isRidgeThruster(pod.role); }

BodySide bodySide(ThrusterGeometry const& pod) {
    return pod.side == ThrusterSide::k_left ? BodySide::k_left : BodySide::k_right;
}

double outsideMm(std::span<BodyPart const> parts, V const& p) {
    double least = std::numeric_limits<double>::infinity();
    for (BodyPart const& part : parts) {
        least = std::min(least, bodyPartOutsideMm(part, p.x, p.y, p.z));
    }
    return least;
}

V restNozzle(ThrusterGeometry const& pod) {
    return mmOf(pod.center) + k_thruster_idle_axis * (k_pod_outlet_depth_share * whole(pod.radius));
}

// Calls `check(suit, pod, root)` for every pod of every suit.
template <typename Check>
void forEveryRoot(Check const& check) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        ASSERT_EQ(roots.size(), pods.size());
        for (std::size_t i = 0; i < pods.size(); ++i) {
            SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " pod " << i);
            check(suit, pods[i], roots[i]);
        }
    }
}

// The trunk of a pod at rest toward exhaust `axis`, drawn to the orb centre `centre` (body frame,
// mm), composed as the header composes it: one span from the root, its arrival handle capped by
// `thrusterArrivalReachMm` of the root toward `axis`.
std::vector<TubeSample> trunkTo(ThrusterGeometry const& pod, ThrusterRoot const& root,
                                V const& centre, V const& axis) {
    double const depth = k_pod_outlet_depth_share * whole(pod.radius);
    std::vector<CubicSpan> const spans{thrusterStalk(mmOf(root.point), root.tangent, centre, axis,
                                                     depth, k_thruster_stalk_radius_mm,
                                                     thrusterArrivalReachMm(root, axis))
                                           .curve};
    return sampleTube(spans, k_thruster_stalk_samples, k_thruster_stalk_radius_mm,
                      k_thruster_stalk_radius_mm);
}

// The trunk of a pod at rest toward exhaust `axis`, drawn to its rest centre.
std::vector<TubeSample> trunkAlong(ThrusterGeometry const& pod, ThrusterRoot const& root,
                                   V const& axis) {
    return trunkTo(pod, root, mmOf(pod.center), axis);
}

// The centre of `pod` slid for its jet `k`: `c + thrusterJetSlideMm(suit, role, side, k)`.
V slidCentre(suit::SuitType suit, ThrusterGeometry const& pod, std::size_t k) {
    return mmOf(pod.center) + thrusterJetSlideMm(suit, pod.role, pod.side, k);
}

// The centre of `other` slid for the body-frame exhaust `e`.
V slidCentreFor(suit::SuitType suit, ThrusterGeometry const& other, V const& e) {
    return mmOf(other.center) + thrusterSlideMm(suit, other.role, other.side, e);
}

// The trunk of a pod toward its jet `k`, drawn to its slid centre.
std::vector<TubeSample> slidTrunk(suit::SuitType suit, ThrusterGeometry const& pod,
                                  ThrusterRoot const& root, std::size_t k) {
    return trunkTo(pod, root, slidCentre(suit, pod, k), thrusterJetDirection(k, pod.side));
}

// The rest trunk of a pod along the idle axis.
std::vector<TubeSample> restTrunk(ThrusterGeometry const& pod, ThrusterRoot const& root) {
    return trunkAlong(pod, root, k_thruster_idle_axis);
}

TEST(ThrusterRootsTest, EverySuitHasOneRootPerPod) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(thrusterRoots(suit).size(), suitThrusters(suit).size());
    }
}

TEST(ThrusterRootsTest, EachRoleRidesItsBone) {
    forEveryRoot([](suit::SuitType, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        Bone const want = isFoot(pod) ? thrusterBone(pod) : Bone::k_chest;
        EXPECT_EQ(root.bone, want);
    });
}

TEST(ThrusterRootsTest, LeftAndRightTwinsMirrorExactly) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].side != ThrusterSide::k_left) continue;
            auto const twin = std::ranges::find_if(pods, [&](ThrusterGeometry const& other) {
                return other.side == ThrusterSide::k_right && other.role == pods[i].role &&
                       other.center.right == -pods[i].center.right &&
                       other.center.forward == pods[i].center.forward &&
                       other.center.up == pods[i].center.up;
            });
            ASSERT_NE(twin, pods.end()) << "pod " << i;
            ThrusterRoot const& left = roots[i];
            ThrusterRoot const& right =
                roots[static_cast<std::size_t>(std::distance(pods.begin(), twin))];
            EXPECT_EQ(left.point.right, -right.point.right);
            EXPECT_EQ(left.point.forward, right.point.forward);
            EXPECT_EQ(left.point.up, right.point.up);
            EXPECT_EQ(left.tangent.x, -right.tangent.x);
            EXPECT_EQ(left.tangent.y, right.tangent.y);
            EXPECT_EQ(left.tangent.z, right.tangent.z);
            EXPECT_EQ(left.arrival_reach_mm, right.arrival_reach_mm);
            EXPECT_EQ(left.arrival_reach_long_mm, right.arrival_reach_long_mm);
        }
    }
}

// The seat form's surface samples and the depth read from them (defined below).
std::vector<V> seatSurface(suit::SuitType suit);
double seatDepthMm(suit::SuitType suit, std::span<V const> surface, V const& p);

// A heel pod roots at the core foot box's centre on its side, inside that side's drawn foot, on
// its foot bone, with the tangent pointing from the point to the pod's centre.
TEST(ThrusterRootsTest, AHeelRootIsTheFootBoxCentreOnItsFootPointingAtThePod) {
    int heels = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isHeelThruster(pod.role)) return;
        ++heels;
        Bone const foot = pod.side == ThrusterSide::k_left ? Bone::k_left_foot : Bone::k_right_foot;
        EXPECT_EQ(root.bone, foot);
        EXPECT_EQ(root.bone, thrusterBone(pod));
        BodyProportions const& p =
            k_suit_geometry_inputs[static_cast<std::size_t>(suit)].body_proportions;
        MilliMeterI32 const sigma_hip =
            pod.center.right < 0 * mm ? -p.hip_half_width : p.hip_half_width;
        EXPECT_EQ(root.point.right, sigma_hip);
        EXPECT_EQ(root.point.forward, p.foot_forward);
        EXPECT_EQ(root.point.up, p.inflation + p.foot_half.up);
        BodySide const side =
            pod.side == ThrusterSide::k_left ? BodySide::k_left : BodySide::k_right;
        V const point = mmOf(root.point);
        for (BodyPart const& part : suitBody(suit)) {
            if (part.kind != BodyPartKind::k_foot || part.side != side) continue;
            EXPECT_LT(bodyPartOutsideMm(part, point.x, point.y, point.z), 0.0);
        }
        V const toward = mmOf(pod.center) - point;
        EXPECT_NEAR(magnitude(root.tangent), 1.0, 1e-9);
        EXPECT_GT(dot(root.tangent, toward), 0.0);
        EXPECT_NEAR(dot(root.tangent, toward), magnitude(toward), 1e-6);
    });
    EXPECT_GT(heels, 0);
}

TEST(ThrusterRootsTest, TangentsAreUnit) {
    forEveryRoot([](suit::SuitType, ThrusterGeometry const&, ThrusterRoot const& root) {
        EXPECT_NEAR(dot(root.tangent, root.tangent), 1.0, 1e-9);
    });
}

TEST(ThrusterRootsTest, MainTangentsHeadDown) {
    forEveryRoot([](suit::SuitType, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod)) return;
        EXPECT_LT(root.tangent.z, 0.0);
    });
}

TEST(ThrusterRootsTest, AskingTwiceGivesTheSameRoots) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterRoot const> const first = thrusterRoots(suit);
        std::span<ThrusterRoot const> const second = thrusterRoots(suit);
        ASSERT_EQ(first.size(), second.size());
        for (std::size_t i = 0; i < first.size(); ++i) {
            EXPECT_EQ(first[i].bone, second[i].bone);
            EXPECT_EQ(first[i].point, second[i].point);
            EXPECT_EQ(first[i].arrival_reach_mm, second[i].arrival_reach_mm);
            EXPECT_EQ(first[i].tangent.x, second[i].tangent.x);
            EXPECT_EQ(first[i].tangent.y, second[i].tangent.y);
            EXPECT_EQ(first[i].tangent.z, second[i].tangent.z);
        }
    }
}

TEST(ThrusterRootsTest, AtRestATrunkStaysAheadOfItsRoot) {
    forEveryRoot([](suit::SuitType, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        std::vector<TubeSample> const trunk = restTrunk(pod, root);
        ASSERT_GT(trunk.size(), 1U);
        V const start = mmOf(root.point);
        for (std::size_t j = 1; j < trunk.size(); ++j) {
            EXPECT_GT(dot(trunk[j].center_mm - start, root.tangent), 0.0) << "sample " << j;
        }
    });
}

TEST(ThrusterRootsTest, EveryTrunkOfEveryAllowedJetStaysAheadOfItsRootAtRest) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
        V const start = mmOf(root.point);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if (((forbidden >> k) & 1U) != 0U) continue;
            std::vector<TubeSample> const trunk = slidTrunk(suit, pod, root, k);
            for (std::size_t j = 1; j < trunk.size(); ++j) {
                EXPECT_GT(dot(trunk[j].center_mm - start, root.tangent), 0.0)
                    << "direction " << k << " sample " << j;
            }
        }
    });
}

TEST(ThrusterRootsTest, AtRestNoTrunkRunsDeepInsideTheDrawnBody) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isFoot(pod)) return;
        std::span<BodyPart const> const body = suitBody(suit);
        for (TubeSample const& sample : restTrunk(pod, root)) {
            EXPECT_GE(outsideMm(body, sample.center_mm), -(sample.radius_mm + k_root_sink_mm))
                << "arc " << sample.arc_mm;
        }
    });
}

// The first sample a trunk's centre must lie outside the spine ridge from: every pod but a heel pod
// roots inside the ridge and leaves it by sample 3; a heel pod's trunk is not drawn and roots in
// the foot, far from the ridge.
std::size_t spineExitSample(ThrusterGeometry const& pod) { return isFoot(pod) ? 0U : 3U; }

TEST(ThrusterRootsTest, EveryRootButAHeelRootLiesInsideTheSpineRidge) {
    int roots = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isFoot(pod)) return;
        ++roots;
        V const p = mmOf(root.point);
        EXPECT_LT(render3d::spineRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0);
    });
    EXPECT_GT(roots, 0);
}

TEST(ThrusterRootsTest, AtRestNoTrunkCentreLiesInsideTheSpineRidgePastItsExitSample) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        std::vector<TubeSample> const trunk = restTrunk(pod, root);
        for (std::size_t j = spineExitSample(pod); j < trunk.size(); ++j) {
            V const& p = trunk[j].center_mm;
            EXPECT_GE(render3d::spineRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0) << "sample " << j;
        }
    });
}

TEST(ThrusterRootsTest, IsMainThrusterNamesExactlyTheFourMainRoles) {
    for (ThrusterRole const role : {ThrusterRole::k_main_lower, ThrusterRole::k_main_upper,
                                    ThrusterRole::k_main_lower_outer, ThrusterRole::k_main_rear}) {
        EXPECT_TRUE(isMainThruster(role));
    }
    for (ThrusterRole const role : {ThrusterRole::k_waist, ThrusterRole::k_shoulder,
                                    ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner}) {
        EXPECT_FALSE(isMainThruster(role));
    }
}

// Calls `check(trunk)` for the rest trunk of a pod toward the idle axis and, drawn to its slid
// centre, toward every allowed jet.
template <typename Check>
void forEveryAllowedTrunk(suit::SuitType suit, ThrusterGeometry const& pod,
                          ThrusterRoot const& root, Check const& check) {
    {
        SCOPED_TRACE("idle axis");
        check(restTrunk(pod, root));
    }
    U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        if (((forbidden >> k) & 1U) != 0U) continue;
        SCOPED_TRACE(::testing::Message() << "direction " << k);
        check(slidTrunk(suit, pod, root, k));
    }
}

TEST(ThrusterRootsTest, EveryTrunkSampleOfEveryAllowedJetHasTheStalkRadius) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        forEveryAllowedTrunk(suit, pod, root, [](std::vector<TubeSample> const& trunk) {
            ASSERT_FALSE(trunk.empty());
            for (std::size_t j = 0; j < trunk.size(); ++j) {
                EXPECT_DOUBLE_EQ(trunk[j].radius_mm, k_thruster_stalk_radius_mm) << "sample " << j;
            }
        });
    });
}

// Smoke: every trunk of every suit, composed as the header composes it (to the slid centre on a
// jet), ends on its bell's back and, unless the exhaust points back at the stalk's start, its curve
// arrives along the axis.
TEST(ThrusterRootsTest, EveryTrunkEndsOnItsBellsBackAndArrivesAlongTheAxis) {
    double const cos_1_degree = std::cos(std::numbers::pi / 180.0);
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        struct Target {
            V axis;
            V centre;
        };
        std::vector<Target> targets{{k_thruster_idle_axis, mmOf(pod.center)}};
        U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if (((forbidden >> k) & 1U) == 0U) {
                targets.push_back({thrusterJetDirection(k, pod.side), slidCentre(suit, pod, k)});
            }
        }
        V const start = mmOf(root.point);
        for (Target const& target : targets) {
            V const& axis = target.axis;
            SCOPED_TRACE(::testing::Message()
                         << "axis " << axis.x << " " << axis.y << " " << axis.z);
            ThrusterStalk const stalk =
                thrusterStalk(start, root.tangent, target.centre, axis,
                              k_pod_outlet_depth_share * whole(pod.radius),
                              k_thruster_stalk_radius_mm, thrusterArrivalReachMm(root, axis));
            std::vector<TubeSample> const trunk = trunkTo(pod, root, target.centre, axis);
            ASSERT_FALSE(trunk.empty());
            V const end = trunk.back().center_mm;
            EXPECT_NEAR(end.x, stalk.bell_mm.x, 1e-9);
            EXPECT_NEAR(end.y, stalk.bell_mm.y, 1e-9);
            EXPECT_NEAR(end.z, stalk.bell_mm.z, 1e-9);
            // The curve's own arrival, not the sampled last chord: sampleTube's last tangent is a
            // chord over the last piece, which the headers do not bound against the arrival.
            if (dot(axis, stalk.bell_mm - start) >= 0.0) {
                V const arrival = normalized(stalk.curve.control_mm[3] - stalk.curve.control_mm[2]);
                EXPECT_GE(dot(arrival, axis), cos_1_degree);
            }
        }
    });
}

TEST(ThrusterRootsTest, NoTrunkOfAnyAllowedJetRunsDeepInsideTheDrawnBody) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isFoot(pod)) return;
        std::span<BodyPart const> const body = suitBody(suit);
        forEveryAllowedTrunk(suit, pod, root, [&](std::vector<TubeSample> const& trunk) {
            for (TubeSample const& sample : trunk) {
                EXPECT_GE(outsideMm(body, sample.center_mm), -(sample.radius_mm + k_root_sink_mm))
                    << "arc " << sample.arc_mm;
            }
        });
    });
}

TEST(ThrusterRootsTest, NoTrunkCentreOfAnyAllowedJetLiesInsideTheSpineRidgePastItsExitSample) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        forEveryAllowedTrunk(suit, pod, root, [&](std::vector<TubeSample> const& trunk) {
            for (std::size_t j = 0; j < trunk.size(); ++j) {
                V const& p = trunk[j].center_mm;
                if (j < spineExitSample(pod)) continue;
                EXPECT_GE(render3d::spineRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0)
                    << "sample " << j;
            }
        });
    });
}

// Distance (mm) from `p` to the solid box, 0 inside. Half extents in the weapon-box convention:
// `x` along `right`, `y` along `up`, `z` along `forward`.
double boxDistanceMm(WeaponBoxPose const& box, V const& p) {
    V const c{box.center.x.numerical_value_in(mm), box.center.y.numerical_value_in(mm),
              box.center.z.numerical_value_in(mm)};
    V const d = p - c;
    double const ex =
        std::max(0.0, std::abs(dot(d, box.right)) - box.half_extents.x.numerical_value_in(mm));
    double const ey =
        std::max(0.0, std::abs(dot(d, box.up)) - box.half_extents.y.numerical_value_in(mm));
    double const ez =
        std::max(0.0, std::abs(dot(d, box.forward)) - box.half_extents.z.numerical_value_in(mm));
    return std::sqrt((ex * ex) + (ey * ey) + (ez * ez));
}

TEST(ThrusterRootsTest, NoRidgeOrShoulderTrunkOfAnyAllowedJetEntersAStowSolid) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isRidge(pod) && !isShoulder(pod)) return;
        std::vector<ArmLayoutStow> const stows =
            armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up);
        forEveryAllowedTrunk(suit, pod, root, [&](std::vector<TubeSample> const& trunk) {
            for (ArmLayoutStow const& stow : stows) {
                for (std::size_t s = 0; s < stow.solid_count; ++s) {
                    for (std::size_t j = 0; j < trunk.size(); ++j) {
                        TubeSample const& sample = trunk[j];
                        double const allowed_inside_mm = isShoulder(pod) && j == 0 ? 1.0 : 0.0;
                        EXPECT_GE(boxDistanceMm(stow.solids[s], sample.center_mm),
                                  sample.radius_mm - allowed_inside_mm)
                            << "weapon " << static_cast<int>(stow.weapon) << " solid " << s
                            << " arc " << sample.arc_mm;
                    }
                }
            }
        });
    });
}

TEST(ThrusterRootsTest, RidgeTrunksOfOneSideOverlapAtMostTheAllowedDepthAtRest) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        for (std::size_t a = 0; a < pods.size(); ++a) {
            for (std::size_t b = a + 1; b < pods.size(); ++b) {
                if (!isRidge(pods[a]) || !isRidge(pods[b]) || pods[a].side != pods[b].side) {
                    continue;
                }
                SCOPED_TRACE(::testing::Message()
                             << "suit " << static_cast<int>(suit) << " pods " << a << " " << b);
                std::vector<TubeSample> const ta = restTrunk(pods[a], roots[a]);
                std::vector<TubeSample> const tb = restTrunk(pods[b], roots[b]);
                double const u =
                    std::max(mmOf(roots[a].point).z, mmOf(roots[b].point).z) - k_root_merge_drop_mm;
                double deepest = -std::numeric_limits<double>::infinity();
                for (TubeSample const& p : ta) {
                    for (TubeSample const& q : tb) {
                        if (p.center_mm.z > u || q.center_mm.z > u) continue;
                        V const d = p.center_mm - q.center_mm;
                        deepest =
                            std::max(deepest, p.radius_mm + q.radius_mm - std::sqrt(dot(d, d)));
                    }
                }
                EXPECT_LE(deepest, k_root_pair_overlap_max_mm);
            }
        }
    }
}

// Points on both glutes' surfaces, by latitude and longitude of each ellipsoid.
std::vector<V> seatSurface(suit::SuitType suit) {
    render3d::SeatForm const s = render3d::seatForm(suit);
    constexpr int k_lat = 48;
    constexpr int k_lon = 96;
    std::vector<V> out;
    for (double const mirror : {1.0, -1.0}) {
        for (int i = 0; i <= k_lat; ++i) {
            double const theta = std::numbers::pi * i / k_lat;
            for (int j = 0; j < k_lon; ++j) {
                double const phi = 2.0 * std::numbers::pi * j / k_lon;
                out.push_back(
                    {mirror * (s.center[0] + (s.radii[0] * std::sin(theta) * std::cos(phi))),
                     s.center[1] + (s.radii[1] * std::sin(theta) * std::sin(phi)),
                     s.center[2] + (s.radii[2] * std::cos(theta))});
            }
        }
    }
    return out;
}

// How deep `p` lies inside the seat form (0 outside), by the nearest surface sample: never below
// the true depth by more than the sampling's spacing.
double seatDepthMm(suit::SuitType suit, std::span<V const> surface, V const& p) {
    if (render3d::seatFormOutsideMm(suit, p.x, p.y, p.z) >= 0.0) return 0.0;
    double nearest = std::numeric_limits<double>::infinity();
    for (V const& x : surface) nearest = std::min(nearest, magnitude(x - p));
    return nearest;
}

TEST(ThrusterRootsTest, NoRidgeTrunkOfAnyAllowedJetRunsDeepInsideTheSeatForm) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isRidge(pod)) return;
        std::vector<V> const surface = seatSurface(suit);
        forEveryAllowedTrunk(suit, pod, root, [&](std::vector<TubeSample> const& trunk) {
            for (TubeSample const& sample : trunk) {
                EXPECT_LE(seatDepthMm(suit, surface, sample.center_mm),
                          sample.radius_mm + k_root_sink_mm)
                    << "arc " << sample.arc_mm;
            }
        });
    });
}

TEST(ThrusterRootsTest, IsRidgeThrusterNamesTheMainsAndTheWaist) {
    for (ThrusterRole const role :
         {ThrusterRole::k_main_lower, ThrusterRole::k_main_upper, ThrusterRole::k_main_lower_outer,
          ThrusterRole::k_main_rear, ThrusterRole::k_waist}) {
        EXPECT_TRUE(isRidgeThruster(role));
    }
    for (ThrusterRole const role :
         {ThrusterRole::k_shoulder, ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner}) {
        EXPECT_FALSE(isRidgeThruster(role));
    }
}

// --- main roots ---

double footHalfWidth(suit::SuitType suit) {
    return render3d::k_spine_foot_half_width_mm[static_cast<std::size_t>(suit)];
}
double floorUp(suit::SuitType suit) { return whole(suitGeometry(suit).stow_floor_up); }
double fallRear(suit::SuitType suit, double up) {
    return render3d::spineRidgeRearMm(suit, up, 0.0);
}

bool isInnerSlot(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_rear;
}
bool isRearRow(ThrusterRole role) {
    return role == ThrusterRole::k_main_rear || role == ThrusterRole::k_main_upper;
}
bool sideHasRearRow(suit::SuitType suit, ThrusterSide side) {
    return std::ranges::any_of(suitThrusters(suit), [&](ThrusterGeometry const& pod) {
        return pod.side == side && pod.role == ThrusterRole::k_main_rear;
    });
}

// A right main root recomputed by the header's rule: `s - k_root_sink_mm ν` before rounding, and
// `ν`.
struct MainRule {
    V sunk;
    V nu;
};
MainRule mainRule(suit::SuitType suit, ThrusterGeometry const& pod) {
    double const floor = floorUp(suit);
    double const bottom = render3d::spineRidgeBottomMm(suit);
    double const f_mid = (fallRear(suit, floor) + fallRear(suit, bottom)) / 2.0;
    double f_row = f_mid;
    if (sideHasRearRow(suit, pod.side)) {
        f_row = isRearRow(pod.role) ? f_mid - k_root_row_offset_mm : f_mid + k_root_row_offset_mm;
    }
    // `ρ` grows towards the core back as `up` falls.
    double lo = bottom;
    double hi = floor;
    for (int i = 0; i < 60; ++i) {
        double const mid = (lo + hi) / 2.0;
        if (fallRear(suit, mid) > f_row) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    double const u_row = (lo + hi) / 2.0;
    V const n = normalized(V{0.0, -1.0, fallRear(suit, u_row + 0.5) - fallRear(suit, u_row - 0.5)});
    bool const inner = isInnerSlot(pod.role);
    V const s{inner ? k_root_inner_x_mm : footHalfWidth(suit), f_row, u_row};
    V const nu = inner ? n : normalized(V{1.0, 0.0, 0.0} + n);
    return {.sunk = s - (nu * k_root_sink_mm), .nu = nu};
}

// Calls `check(suit, pod, root)` for every main pod of every suit.
template <typename Check>
void forEveryMainRoot(Check const& check) {
    int mains = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod)) return;
        ++mains;
        check(suit, pod, root);
    });
    EXPECT_GT(mains, 0);
}

TEST(ThrusterRootsTest, OnlyAMainOrWaistRootCapsItsArrivalReach) {
    double const inf = std::numeric_limits<double>::infinity();
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isMain(pod)) {
            EXPECT_EQ(root.arrival_reach_mm, k_root_arrival_reach_mm);
            EXPECT_EQ(root.arrival_reach_long_mm,
                      k_root_arrival_reach_long_mm[static_cast<std::size_t>(suit)]);
        } else if (pod.role == ThrusterRole::k_waist) {
            EXPECT_EQ(root.arrival_reach_mm, k_root_arrival_reach_mm);
            EXPECT_EQ(root.arrival_reach_long_mm, root.arrival_reach_mm);
        } else {
            EXPECT_EQ(root.arrival_reach_mm, inf);
            EXPECT_EQ(root.arrival_reach_long_mm, inf);
        }
    });
}

// --- thrusterArrivalReachMm ---

// Caps chosen apart so every class is visible; the function is pure in them.
constexpr ThrusterRoot k_bent{.arrival_reach_mm = 10.0, .arrival_reach_long_mm = 50.0};

TEST(ThrusterArrivalReachMmTest, AnUnboundedOrEqualLongCapGivesTheShortCapOnEveryAxis) {
    ThrusterRoot const unbounded{.arrival_reach_mm = 10.0};
    ThrusterRoot const equal{.arrival_reach_mm = 10.0, .arrival_reach_long_mm = 10.0};
    ThrusterRoot const both_inf{};
    for (V const& axis : {k_thruster_idle_axis, V{0.0, -1.0, 0.0}, V{0.0, 0.0, -1.0},
                          V{0.0, 1.0, 0.0}, V{1.0, -0.3, 0.2}}) {
        EXPECT_EQ(thrusterArrivalReachMm(unbounded, axis), 10.0);
        EXPECT_EQ(thrusterArrivalReachMm(equal, axis), 10.0);
        EXPECT_EQ(thrusterArrivalReachMm(both_inf, axis), std::numeric_limits<double>::infinity());
    }
}

TEST(ThrusterArrivalReachMmTest, ABackwardAxisGivesTheLongCap) {
    for (V const& axis :
         {k_thruster_idle_axis, V{0.0, -1.0, 0.0}, V{0.0, -1.0, -1.0}, V{0.5, -1.0, 0.5}}) {
        EXPECT_NEAR(thrusterArrivalReachMm(k_bent, axis), 50.0, 1e-9)
            << axis.x << " " << axis.y << " " << axis.z;
    }
}

TEST(ThrusterArrivalReachMmTest, ADownLevelOrForwardAxisGivesTheShortCap) {
    for (V const& axis : {V{0.0, 0.0, -1.0}, V{0.0, 1.0, -1.0}, V{1.0, 0.0, 0.0}}) {
        EXPECT_EQ(thrusterArrivalReachMm(k_bent, axis), 10.0)
            << axis.x << " " << axis.y << " " << axis.z;
    }
}

TEST(ThrusterArrivalReachMmTest, HalfWayBackwardGivesTheMeanOfTheCaps) {
    // Forward share -sqrt(2)/4 of a unit axis.
    double const y = -std::numbers::sqrt2 / 4.0;
    V const axis{0.0, y, -std::sqrt(1.0 - (y * y))};
    EXPECT_NEAR(thrusterArrivalReachMm(k_bent, axis), 30.0, 1e-9);
}

TEST(ThrusterArrivalReachMmTest, IsScaleInvariant) {
    for (V const& axis : {k_thruster_idle_axis, V{0.0, -0.3, -1.0}, V{0.2, -0.5, -0.4}}) {
        double const unit = thrusterArrivalReachMm(k_bent, axis);
        EXPECT_NEAR(thrusterArrivalReachMm(k_bent, axis * 0.01), unit, 1e-9);
        EXPECT_NEAR(thrusterArrivalReachMm(k_bent, axis * 100.0), unit, 1e-9);
    }
}

TEST(ThrusterArrivalReachMmTest, IsContinuous) {
    // Sweeps the forward component across both clamp knees and the linear band between.
    for (int i = -1100; i <= 200; ++i) {
        V const axis{0.0, i * 1e-3, -1.0};
        double const here = thrusterArrivalReachMm(k_bent, axis);
        for (V const& step : {V{1e-6, 0.0, 0.0}, V{0.0, 1e-6, 0.0}, V{0.0, 0.0, 1e-6}}) {
            EXPECT_LT(std::abs(thrusterArrivalReachMm(k_bent, axis + step) - here), 1e-3) << i;
        }
    }
}

TEST(ThrusterRootsTest, ARightMainRootIsTheRuleRecomputedFromTheRidgesPublicRear) {
    forEveryMainRoot(
        [](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
            if (pod.side != ThrusterSide::k_right) return;  // The left is the mirror test's.
            MainRule const rule = mainRule(suit, pod);
            V const p = mmOf(root.point);
            EXPECT_NEAR(p.x, rule.sunk.x, 0.5);
            EXPECT_NEAR(p.y, rule.sunk.y, 0.5);
            EXPECT_NEAR(p.z, rule.sunk.z, 0.5);
            V want = rule.nu;
            if (isInnerSlot(pod.role)) {
                V const w = normalized(restNozzle(pod) - p);
                if (dot(rule.nu, w) >= 0.0) want = normalized(rule.nu + w);
            }
            EXPECT_NEAR(root.tangent.x, want.x, 1e-9);
            EXPECT_NEAR(root.tangent.y, want.y, 1e-9);
            EXPECT_NEAR(root.tangent.z, want.z, 1e-9);
        });
}

TEST(ThrusterRootsTest, EveryMainRootLiesInsideTheSpineRidgeBetweenItsBottomAndTheFloor) {
    forEveryMainRoot([](suit::SuitType suit, ThrusterGeometry const&, ThrusterRoot const& root) {
        V const p = mmOf(root.point);
        EXPECT_LT(render3d::spineRidgeOutsideMm(suit, p.x, p.y, p.z, 0.0), 0.0);
        EXPECT_GT(p.z, render3d::spineRidgeBottomMm(suit));
        EXPECT_LT(p.z, floorUp(suit));
    });
}

TEST(ThrusterRootsTest, AnInnerMainRootStandsTheInnerSpacingOffTheMirrorPlane) {
    forEveryMainRoot([](suit::SuitType, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isInnerSlot(pod.role)) return;
        EXPECT_EQ(std::abs(whole(root.point.right)), k_root_inner_x_mm);
    });
}

TEST(ThrusterRootsTest, ACornerMainRootLeavesTheFootsCornerFortyFiveDegreesToItsSideAndDown) {
    forEveryMainRoot(
        [](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
            if (isInnerSlot(pod.role)) return;
            EXPECT_NEAR(std::abs(root.tangent.x), k_cos_45, 1e-9);
            EXPECT_LT(root.tangent.z, 0.0);
            EXPECT_GT(root.tangent.x * whole(root.point.right), 0.0) << "toward its own side";
            EXPECT_NEAR(std::abs(whole(root.point.right)),
                        footHalfWidth(suit) - (k_root_sink_mm / std::numbers::sqrt2), 0.5);
        });
}

TEST(ThrusterRootsTest, OnATwoRowSideEachRearRowRootLiesBehindAndAboveItsFrontRowSlot) {
    int pairs = 0;
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        for (std::size_t a = 0; a < pods.size(); ++a) {
            if (!isMain(pods[a]) || !isRearRow(pods[a].role)) continue;
            if (!sideHasRearRow(suit, pods[a].side)) continue;
            ThrusterRole const front = pods[a].role == ThrusterRole::k_main_rear
                                           ? ThrusterRole::k_main_lower
                                           : ThrusterRole::k_main_lower_outer;
            for (std::size_t b = 0; b < pods.size(); ++b) {
                if (pods[b].side != pods[a].side || pods[b].role != front) continue;
                ++pairs;
                SCOPED_TRACE(::testing::Message()
                             << "suit " << static_cast<int>(suit) << " pods " << a << " " << b);
                EXPECT_LT(whole(roots[a].point.forward), whole(roots[b].point.forward));
                EXPECT_GT(whole(roots[a].point.up), whole(roots[b].point.up));
            }
        }
    }
    EXPECT_GT(pairs, 0);
}

TEST(ThrusterRootsTest, TheInnerMainPairFitsOnEverySuitsFoot) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_LE(k_root_inner_x_mm + k_thruster_stalk_radius_mm, footHalfWidth(suit))
            << static_cast<int>(suit);
    }
}

TEST(ThrusterRootsTest, NoMainTrunkOfAnyAllowedJetPassesThroughAnotherOrb) {
    forEveryMainRoot(
        [](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
            std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
            // `e` the trunk's exhaust; none on the idle axis, every other orb at rest.
            auto const check = [&](std::vector<TubeSample> const& trunk, std::optional<V> const& e,
                                   bool excepted) {
                for (ThrusterGeometry const& other : pods) {
                    if (&other == &pod) continue;
                    V const other_centre =
                        e.has_value() ? slidCentreFor(suit, other, *e) : mmOf(other.center);
                    double clear = k_thruster_stalk_radius_mm + whole(other.radius);
                    if (excepted && other.role == ThrusterRole::k_main_lower &&
                        other.side == pod.side) {
                        clear -= 2.0;
                    }
                    for (std::size_t j = 0; j < trunk.size(); ++j) {
                        EXPECT_GE(magnitude(trunk[j].center_mm - other_centre), clear)
                            << "sample " << j;
                    }
                }
            };
            {
                SCOPED_TRACE("idle axis");
                check(restTrunk(pod, root), std::nullopt, false);
            }
            U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if (((forbidden >> k) & 1U) != 0U) continue;
                SCOPED_TRACE(::testing::Message() << "direction " << k);
                bool const excepted =
                    suit == suit::SuitType::k_heavy && pod.role == ThrusterRole::k_main_rear &&
                    k_jet_directions[k] == JetDirection{.out = 1, .forward = -1, .up = 1};
                check(slidTrunk(suit, pod, root, k), thrusterJetDirection(k, pod.side), excepted);
            }
        });
}

// --- the MERC stilt of every pod but a heel pod ---

// One point of a stilt's axis: its parameter `s`, centre `S(s)` and radius `q(s)`.
struct StiltSample {
    double s;
    V at;
    double radius;
};

constexpr int k_stilt_steps = 64;

// The stilt from `point` to `to` as the header composes it, sampled at `k_stilt_steps + 1` points.
std::vector<StiltSample> stiltTo(ThrusterRoot const& root, V const& to) {
    V const from = mmOf(root.point);
    std::vector<StiltSample> stilt;
    for (int i = 0; i <= k_stilt_steps; ++i) {
        double const s = static_cast<double>(i) / k_stilt_steps;
        stilt.push_back(
            {s, from + ((to - from) * s),
             k_thruster_stilt_root_radius_mm +
                 ((k_thruster_stilt_tip_radius_mm - k_thruster_stilt_root_radius_mm) * s)});
    }
    return stilt;
}

// Calls `check(stilt, other_centre)` for the stilt of `pod` to its rest centre (every other orb at
// rest) and to its slid centre for every allowed jet (every other orb slid for that jet's
// exhaust); `other_centre(j)` is then the centre of pod `j` of `suitThrusters(suit)`.
template <typename Check>
void forEveryStilt(suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root,
                   Check const& check) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    {
        SCOPED_TRACE("idle axis");
        check(stiltTo(root, mmOf(pod.center)), [&](std::size_t j) { return mmOf(pods[j].center); });
    }
    U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        if (((forbidden >> k) & 1U) != 0U) continue;
        SCOPED_TRACE(::testing::Message() << "direction " << k);
        V const e = thrusterJetDirection(k, pod.side);
        check(stiltTo(root, slidCentre(suit, pod, k)),
              [&](std::size_t j) { return slidCentreFor(suit, pods[j], e); });
    }
}

double drawnPack(suit::SuitType suit, V const& p) {
    return render3d::packRidgeOutsideMm(suit, p.x, p.y, p.z);
}

// Calls `check(suit, pod, root)` for every pod but a heel pod of every suit, and checks that
// mains, shoulders and a waist are among them.
template <typename Check>
void forEveryStiltRoot(Check const& check) {
    int mains = 0;
    int shoulders = 0;
    int waists = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isFoot(pod)) return;
        mains += isMain(pod) ? 1 : 0;
        shoulders += isShoulder(pod) ? 1 : 0;
        waists += pod.role == ThrusterRole::k_waist ? 1 : 0;
        check(suit, pod, root);
    });
    EXPECT_GT(mains, 0);
    EXPECT_GT(shoulders, 0);
    EXPECT_GT(waists, 0);
}

TEST(ThrusterRootsTest, EveryStiltStartsInsideTheDrawnPack) {
    forEveryStiltRoot([](suit::SuitType suit, ThrusterGeometry const&, ThrusterRoot const& root) {
        EXPECT_LT(drawnPack(suit, mmOf(root.point)), 0.0);
    });
}

TEST(ThrusterRootsTest, EveryStiltLeavesThePackByItsRolesShareAndItsAxisStaysOutside) {
    forEveryStiltRoot(
        [](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
            double const by = pod.role == ThrusterRole::k_waist ? 0.75 : 0.5;
            forEveryStilt(suit, pod, root, [&](std::vector<StiltSample> const& stilt, auto const&) {
                std::size_t exit = stilt.size();
                for (std::size_t i = 0; i < stilt.size() && stilt[i].s <= by; ++i) {
                    if (drawnPack(suit, stilt[i].at) >= stilt[i].radius) {
                        exit = i;
                        break;
                    }
                }
                ASSERT_LT(exit, stilt.size()) << "the surface never clears the pack by " << by;
                for (std::size_t i = exit; i < stilt.size(); ++i) {
                    EXPECT_GE(drawnPack(suit, stilt[i].at), 0.0) << "s " << stilt[i].s;
                }
            });
        });
}

TEST(ThrusterRootsTest, EveryStiltClearsEverySmallCarrierStowSolid) {
    int checked = 0;
    forEveryStiltRoot(
        [&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
            std::vector<ArmLayoutStow> const stows =
                armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up);
            for (ArmLayoutStow const& stow : stows) {
                if (stow.carrier != weapon::WeaponCategoryType::k_small) continue;
                for (std::size_t k = 0; k < stow.solid_count; ++k) {
                    ++checked;
                    forEveryStilt(
                        suit, pod, root, [&](std::vector<StiltSample> const& stilt, auto const&) {
                            for (StiltSample const& sample : stilt) {
                                EXPECT_GE(boxDistanceMm(stow.solids[k], sample.at), sample.radius)
                                    << "weapon " << static_cast<int>(stow.weapon) << " solid " << k
                                    << " s " << sample.s;
                            }
                        });
                }
            }
        });
    EXPECT_GT(checked, 0);
}

TEST(ThrusterRootsTest, EveryStiltClearsEveryOtherOrb) {
    forEveryStiltRoot(
        [](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
            std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
            forEveryStilt(suit, pod, root,
                          [&](std::vector<StiltSample> const& stilt, auto const& other_centre) {
                              for (std::size_t j = 0; j < pods.size(); ++j) {
                                  if (&pods[j] == &pod) continue;
                                  for (StiltSample const& sample : stilt) {
                                      EXPECT_GE(magnitude(sample.at - other_centre(j)),
                                                whole(pods[j].radius) + sample.radius)
                                          << "pod " << j << " s " << sample.s;
                                  }
                              }
                          });
        });
}

TEST(ThrusterRootsTest, EveryStiltClearsTheHelmetsSweep) {
    forEveryStiltRoot(
        [](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
            forEveryStilt(suit, pod, root, [&](std::vector<StiltSample> const& stilt, auto const&) {
                for (StiltSample const& sample : stilt) {
                    EXPECT_GE(
                        render3d::helmetSweepOutsideMm(suit, sample.at.x, sample.at.y, sample.at.z),
                        sample.radius)
                        << "s " << sample.s;
                }
            });
        });
}

// The least radius of curvature of a cubic Bézier, densely sampled from its derivatives.
double leastCurvatureRadiusMm(CubicSpan const& span) {
    auto const& c = span.control_mm;
    double least = std::numeric_limits<double>::infinity();
    constexpr int k_steps = 2000;
    for (int i = 0; i <= k_steps; ++i) {
        double const t = static_cast<double>(i) / k_steps;
        double const m = 1.0 - t;
        V const d1 = ((c[1] - c[0]) * (3.0 * m * m)) + ((c[2] - c[1]) * (6.0 * m * t)) +
                     ((c[3] - c[2]) * (3.0 * t * t));
        V const d2 =
            ((c[2] - (c[1] * 2.0) + c[0]) * (6.0 * m)) + ((c[3] - (c[2] * 2.0) + c[1]) * (6.0 * t));
        double const speed = magnitude(d1);
        double const bend = magnitude(cross(d1, d2));
        if (bend == 0.0) continue;
        least = std::min(least, speed * speed * speed / bend);
    }
    return least;
}

TEST(ThrusterRootsTest, EveryIdleMainTrunkBendsNoTighterThanItsRadius) {
    forEveryMainRoot([](suit::SuitType, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        ThrusterStalk const stalk =
            thrusterStalk(mmOf(root.point), root.tangent, mmOf(pod.center), k_thruster_idle_axis,
                          k_pod_outlet_depth_share * whole(pod.radius), k_thruster_stalk_radius_mm,
                          thrusterArrivalReachMm(root, k_thruster_idle_axis));
        EXPECT_GE(leastCurvatureRadiusMm(stalk.curve), k_thruster_stalk_radius_mm);
    });
}

// At rest a bone's axes are the body axes: the CORE lead-in starts `k_thruster_lead_in_mm` from the
// root along `thrusterLeadDirection(tangent, up, forward)`.
V restLeadStart(ThrusterRoot const& root) {
    V const d = thrusterLeadDirection(root.tangent, V{0.0, 0.0, 1.0}, V{0.0, 1.0, 0.0});
    return mmOf(root.point) + (d * k_thruster_lead_in_mm);
}

TEST(ThrusterRootsTest, AMainLeadInStartsDeeperInTheRidgesFootThanItsRootBelowTheFloor) {
    forEveryMainRoot([](suit::SuitType suit, ThrusterGeometry const&, ThrusterRoot const& root) {
        V const s = restLeadStart(root);
        V const p = mmOf(root.point);
        double const at_root = render3d::spineRidgeOutsideMm(suit, p.x, p.y, p.z);
        EXPECT_LT(render3d::spineRidgeOutsideMm(suit, s.x, s.y, s.z), at_root);
        EXPECT_LT(at_root, 0.0);
        EXPECT_LT(s.z, floorUp(suit));
    });
}

// --- shoulder and waist roots ---

// The right twin's unrounded root: from `from` along unit `step` in steps of 0.25 mm to the first
// point on the asked side of `spineRidgeOutsideMm`'s zero, then `k_root_sink_mm` back along
// `sink`.
V walkedRoot(suit::SuitType suit, V const& from, V const& step, bool to_outside, V const& sink) {
    for (int i = 0; i < 4000; ++i) {
        V const x = from + (step * (0.25 * i));
        double const value = render3d::spineRidgeOutsideMm(suit, x.x, x.y, x.z, 0.0);
        if (to_outside ? value >= 0.0 : value < 0.0) return x - (sink * k_root_sink_mm);
    }
    ADD_FAILURE() << "the walk never met the ridge's surface";
    return from;
}

TEST(ThrusterRootsTest, ARightShoulderRootLeavesTheRidgesTopCornerStraightTowardItsOrb) {
    int shoulders = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isShoulder(pod) || pod.side != ThrusterSide::k_right) return;
        ++shoulders;
        render3d::SpineShoulderArm const arm = render3d::spineShoulderArm(suit);
        V const start{arm.corner[0], arm.corner[1], arm.corner[2] - k_shoulder_root_drop_mm};
        EXPECT_LT(render3d::spineRidgeOutsideMm(suit, start.x, start.y, start.z, 0.0), 0.0);
        V const a = normalized(mmOf(pod.center) - start);
        V const want = walkedRoot(suit, start, a, true, a);
        EXPECT_LE(magnitude(mmOf(root.point) - want), k_rounding_mm);
        EXPECT_NEAR(root.tangent.x, a.x, 1e-9);
        EXPECT_NEAR(root.tangent.y, a.y, 1e-9);
        EXPECT_NEAR(root.tangent.z, a.z, 1e-9);
    });
    EXPECT_GT(shoulders, 0);
}

// `u_w`: midway between the highest box corner of the small-carrier stows' solids and the lowest
// box corner of the other stows' solids.
double waistHeight(suit::SuitType suit) {
    double small_top = -std::numeric_limits<double>::infinity();
    double other_bottom = std::numeric_limits<double>::infinity();
    for (ArmLayoutStow const& stow : armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up)) {
        for (std::size_t k = 0; k < stow.solid_count; ++k) {
            WeaponBoxPose const& box = stow.solids[k];
            double const centre = box.center.z.numerical_value_in(mm);
            double const reach =
                (std::abs(box.right.z) * box.half_extents.x.numerical_value_in(mm)) +
                (std::abs(box.up.z) * box.half_extents.y.numerical_value_in(mm)) +
                (std::abs(box.forward.z) * box.half_extents.z.numerical_value_in(mm));
            if (stow.carrier == weapon::WeaponCategoryType::k_small) {
                small_top = std::max(small_top, centre + reach);
            } else {
                other_bottom = std::min(other_bottom, centre - reach);
            }
        }
    }
    return (small_top + other_bottom) / 2.0;
}

TEST(ThrusterRootsTest, ARightWaistRootIsTheRuleRecomputedFromTheStowRowsAndTheRidge) {
    int waists = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (pod.role != ThrusterRole::k_waist || pod.side != ThrusterSide::k_right) return;
        ++waists;
        V const c = mmOf(pod.center);
        double const u_w = waistHeight(suit);
        V const from{std::abs(c.x), c.y + k_thruster_stalk_radius_mm, u_w};
        V const want = walkedRoot(suit, from, V{-1.0, 0.0, 0.0}, false, V{1.0, 0.0, 0.0});
        V const p = mmOf(root.point);
        EXPECT_LE(magnitude(p - want), k_rounding_mm);
        EXPECT_NEAR(p.z, u_w, 1.0) << "between the two stow rows";
        EXPECT_EQ(root.tangent.x, 1.0);
        EXPECT_EQ(root.tangent.y, 0.0);
        EXPECT_EQ(root.tangent.z, 0.0);
    });
    EXPECT_GT(waists, 0);
}

TEST(ThrusterRootsTest, AWaistRootLiesInFrontOfThePacksRearPlane) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (pod.role != ThrusterRole::k_waist) return;
        double const rear = whole(bodyLandmarks(suitGeometry(suit).body_proportions).backpack_rear);
        EXPECT_GT(whole(root.point.forward), rear);
    });
}

// Smoke: every shoulder and waist root lies inside both the spine ridge and the drawn pack, so
// each trunk and each stilt grows from a solid.
TEST(ThrusterRootsTest, EveryShoulderAndWaistRootLiesInsideBothRidges) {
    int checked = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isShoulder(pod) && pod.role != ThrusterRole::k_waist) return;
        ++checked;
        V const p = mmOf(root.point);
        EXPECT_LT(render3d::spineRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0);
        EXPECT_LT(render3d::packRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0);
    });
    EXPECT_GT(checked, 0);
}

// --- trunk clearances ---

TEST(ThrusterRootsTest, NoTrunkCentreOfAnyAllowedJetComesNearerTheHelmetsSweepThanItsRadius) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isFoot(pod)) return;
        forEveryAllowedTrunk(suit, pod, root, [&](std::vector<TubeSample> const& trunk) {
            for (std::size_t j = 0; j < trunk.size(); ++j) {
                V const& p = trunk[j].center_mm;
                EXPECT_GE(render3d::helmetSweepOutsideMm(suit, p.x, p.y, p.z),
                          k_thruster_stalk_radius_mm)
                    << "sample " << j;
            }
        });
    });
}

// Distance from `p` to the solid pad cone under `socket` (from the cup's bottom circle to the top
// band's lower circle of `buildArmPadMesh`'s profile, about the cup's vertical axis), 0 inside.
double padConeDistanceMm(ArmSocket const& socket, V const& p) {
    double const j = socket.joint_radius_mm;
    double const low_up = socket.root[2] - (k_socket_depth_share[0] * j);
    double const low_radius = (k_socket_radius_share[0] * j) + k_socket_radius_extra_mm[0];
    double const high_up =
        socket.root[2] - ((render3d::k_arm_pad_top_share * j) + render3d::k_arm_pad_bevel_mm);
    double const high_radius = render3d::k_arm_pad_radius_share * j;
    double const rho = std::hypot(p.x - socket.root[0], p.y - (socket.root[1] + k_socket_sink_mm));
    double const share = (p.z - low_up) / (high_up - low_up);
    if (share >= 0.0 && share <= 1.0 && rho <= low_radius + ((high_radius - low_radius) * share)) {
        return 0.0;
    }
    // The profile in the half plane `(rho, up)`: a trapezoid.
    std::array<std::array<double, 2>, 4> const poly{
        {{0.0, low_up}, {low_radius, low_up}, {high_radius, high_up}, {0.0, high_up}}};
    double nearest = std::numeric_limits<double>::infinity();
    for (std::size_t k = 0; k < poly.size(); ++k) {
        std::array<double, 2> const& a = poly[k];
        std::array<double, 2> const& b = poly[(k + 1) % poly.size()];
        double const ex = b[0] - a[0];
        double const ez = b[1] - a[1];
        double const t = std::clamp(
            (((rho - a[0]) * ex) + ((p.z - a[1]) * ez)) / ((ex * ex) + (ez * ez)), 0.0, 1.0);
        nearest = std::min(nearest, std::hypot(rho - (a[0] + (t * ex)), p.z - (a[1] + (t * ez))));
    }
    return nearest;
}

TEST(ThrusterRootsTest, NoTrunkOfAnyAllowedJetTouchesAnArmSocketsPadConeOrRootBall) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isFoot(pod)) return;
        std::vector<ArmSocket> const sockets = armSockets(suit);
        ASSERT_FALSE(sockets.empty());
        forEveryAllowedTrunk(suit, pod, root, [&](std::vector<TubeSample> const& trunk) {
            for (ArmSocket const& socket : sockets) {
                V const ball{socket.root[0], socket.root[1], socket.root[2]};
                for (std::size_t j = 0; j < trunk.size(); ++j) {
                    V const& p = trunk[j].center_mm;
                    EXPECT_GE(padConeDistanceMm(socket, p), trunk[j].radius_mm)
                        << "pad cone of " << socket.root[0] << " sample " << j;
                    EXPECT_GE(magnitude(p - ball), socket.joint_radius_mm + trunk[j].radius_mm)
                        << "root ball of " << socket.root[0] << " sample " << j;
                }
            }
        });
    });
}

// Distance from `p` to the segment `a`–`b`.
double segmentDistanceMm(V const& p, V const& a, V const& b) {
    V const ab = b - a;
    double const len2 = dot(ab, ab);
    double const t = len2 > 0.0 ? std::clamp(dot(p - a, ab) / len2, 0.0, 1.0) : 0.0;
    return magnitude(p - (a + (ab * t)));
}

TEST(ThrusterRootsTest, NoRidgeOrShoulderTrunkOfAnyAllowedJetTouchesARestingTubeArm) {
    int tubes = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isRidge(pod) && !isShoulder(pod)) return;
        std::vector<TubeArmGeometry> arms;
        for (StowSlot const slot : {StowSlot::k_small, StowSlot::k_medium}) {
            for (TubeSide const side : {TubeSide::k_right, TubeSide::k_left}) {
                std::optional<TubeArmGeometry> const arm = tubeArm(suit, slot, side);
                if (arm.has_value()) arms.push_back(*arm);
            }
        }
        tubes += static_cast<int>(arms.size());
        forEveryAllowedTrunk(suit, pod, root, [&](std::vector<TubeSample> const& trunk) {
            for (TubeArmGeometry const& arm : arms) {
                for (std::size_t j = 0; j < trunk.size(); ++j) {
                    EXPECT_GE(
                        segmentDistanceMm(trunk[j].center_mm, mmOf(arm.base), mmOf(arm.rest_end)),
                        whole(arm.radius) + trunk[j].radius_mm)
                        << "sample " << j;
                }
            }
        });
    });
    EXPECT_GT(tubes, 0);
}

// On a shoulder pod the CORE lead-in continues the trunk's own line into the ridge: it starts at
// `point - k_thruster_lead_in_mm tangent`, inside the spine ridge and deeper than the root.
TEST(ThrusterRootsTest, AShoulderLeadInStartsDeeperInTheSpineRidgeThanItsRoot) {
    int shoulders = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isShoulder(pod)) return;
        ++shoulders;
        V const p = mmOf(root.point);
        V const s = p - (root.tangent * k_thruster_lead_in_mm);
        double const at_root = render3d::spineRidgeOutsideMm(suit, p.x, p.y, p.z);
        EXPECT_LT(at_root, 0.0);
        EXPECT_LT(render3d::spineRidgeOutsideMm(suit, s.x, s.y, s.z), at_root);
    });
    EXPECT_GT(shoulders, 0);
}

// CORE's drawn shoulder path at the idle axis, the lead-in into the ridge included, clears every
// arm socket's pad cone and root ball, as the trunk alone does.
TEST(ThrusterRootsTest, AShoulderDrawnPathWithItsLeadInClearsEveryArmSocketsPadConeAndRootBall) {
    int shoulders = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isShoulder(pod)) return;
        ++shoulders;
        std::vector<ArmSocket> const sockets = armSockets(suit);
        ASSERT_FALSE(sockets.empty());
        V const point = mmOf(root.point);
        double const depth = k_pod_outlet_depth_share * whole(pod.radius);
        ThrusterStalk const stalk = thrusterStalk(
            point, root.tangent, mmOf(pod.center), k_thruster_idle_axis, depth,
            k_thruster_stalk_radius_mm, thrusterArrivalReachMm(root, k_thruster_idle_axis));
        std::vector<CubicSpan> const spans{thrusterLeadIn(point, root.tangent, -root.tangent),
                                           stalk.curve};
        std::vector<TubeSample> const path =
            sampleTube(spans, k_thruster_stalk_samples, k_thruster_stalk_radius_mm,
                       k_thruster_stalk_radius_mm);
        ASSERT_FALSE(path.empty());
        for (ArmSocket const& socket : sockets) {
            V const ball{socket.root[0], socket.root[1], socket.root[2]};
            for (std::size_t j = 0; j < path.size(); ++j) {
                V const& p = path[j].center_mm;
                EXPECT_GE(padConeDistanceMm(socket, p), path[j].radius_mm)
                    << "pad cone of " << socket.root[0] << " sample " << j;
                EXPECT_GE(magnitude(p - ball), socket.joint_radius_mm + path[j].radius_mm)
                    << "root ball of " << socket.root[0] << " sample " << j;
            }
        }
    });
    EXPECT_GT(shoulders, 0);
}

// thruster_slide.hpp promises each main slide anchor equals the right twin's root point here.
TEST(ThrusterRoot, MainSlideAnchorsEqualTheRightTwinRoots) {
    for (TrunkSlideAnchor const& anchor : k_trunk_slide_anchors) {
        auto const pods = suitThrusters(anchor.suit);
        auto const roots = thrusterRoots(anchor.suit);
        ASSERT_EQ(roots.size(), pods.size());
        int matched = 0;
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].role != anchor.role || pods[i].side != ThrusterSide::k_right) continue;
            ++matched;
            EXPECT_EQ(roots[i].point.right, anchor.root.right);
            EXPECT_EQ(roots[i].point.forward, anchor.root.forward);
            EXPECT_EQ(roots[i].point.up, anchor.root.up);
        }
        EXPECT_EQ(matched, 1);
    }
}

}  // namespace
}  // namespace unbound::render
