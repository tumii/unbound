// render/thruster_root.hpp against its Doxygen, on every suit, through the public body data: which
// bone each role rides, the waist root's band and lane, the mirror, the sink under the drawn
// surface, the tangent's angle relations and the trunk clauses. Relations only: the suits are
// re-tuned by hand.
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
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

namespace unbound::render {
namespace {

using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_cos_45 = std::numbers::sqrt2 / 2.0;
// The header's tolerance on a root's depth.
constexpr double k_sink_tol_mm = 1.0;
// Below this `n · w` the numeric normal cannot tell the two tangent cases apart.
constexpr double k_normal_doubt = 0.05;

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

// The drawn parts a pod's root is cast onto, by the rule of its role.
std::vector<BodyPart> castParts(suit::SuitType suit, ThrusterGeometry const& pod) {
    std::vector<BodyPart> parts;
    for (BodyPart const& part : suitBody(suit)) {
        bool named = false;
        if (isShoulder(pod)) {
            named = part.kind == BodyPartKind::k_yoke || part.kind == BodyPartKind::k_chest;
        } else if (isFoot(pod)) {
            named = part.kind == BodyPartKind::k_shin && part.side == bodySide(pod);
        } else {
            named = part.kind == BodyPartKind::k_chest || part.kind == BodyPartKind::k_abdomen ||
                    part.kind == BodyPartKind::k_pelvis || part.kind == BodyPartKind::k_yoke ||
                    part.kind == BodyPartKind::k_hip_joint;
        }
        if (named) parts.push_back(part);
    }
    return parts;
}

double outsideMm(std::span<BodyPart const> parts, V const& p) {
    double least = std::numeric_limits<double>::infinity();
    for (BodyPart const& part : parts) {
        least = std::min(least, bodyPartOutsideMm(part, p.x, p.y, p.z));
    }
    return least;
}

// The outward normal of the parts' surface nearest `p`, by central differences.
V surfaceNormal(std::span<BodyPart const> parts, V const& p) {
    double const h = 0.5;
    V const gradient{outsideMm(parts, p + V{h, 0.0, 0.0}) - outsideMm(parts, p - V{h, 0.0, 0.0}),
                     outsideMm(parts, p + V{0.0, h, 0.0}) - outsideMm(parts, p - V{0.0, h, 0.0}),
                     outsideMm(parts, p + V{0.0, 0.0, h}) - outsideMm(parts, p - V{0.0, 0.0, h})};
    return normalized(gradient);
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

// The trunk of a pod at rest toward exhaust `axis`, composed as the header composes it, in the body
// frame: one span from the root, its arrival handle capped by the root's reach.
std::vector<TubeSample> trunkAlong(ThrusterGeometry const& pod, ThrusterRoot const& root,
                                   V const& axis) {
    double const depth = k_pod_outlet_depth_share * whole(pod.radius);
    std::vector<CubicSpan> const spans{
        thrusterStalk(mmOf(root.point), root.tangent, mmOf(pod.center), axis, depth,
                      k_thruster_stalk_radius_mm, root.arrival_reach_mm)
            .curve};
    return sampleTube(spans, k_thruster_stalk_samples, k_thruster_stalk_radius_mm,
                      k_thruster_stalk_radius_mm);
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

// Shipped suits, as found: the waist root lies between the stow floor and the small tube's lower
// edge.
TEST(ThrusterRootsTest, WaistRootsLieBetweenTheStowFloorAndTheCarrierTube) {
    int waists = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (pod.role != ThrusterRole::k_waist) return;
        ++waists;
        TubeArmGeometry const& tube = k_tube_rows[static_cast<std::size_t>(suit)]
                                          .slots[static_cast<std::size_t>(StowSlot::k_small)]
                                          ->right_tube;
        MilliMeterI32 const floor = suitGeometry(suit).stow_floor_up;
        EXPECT_GT(whole(root.point.up), whole(floor));
        EXPECT_LT(whole(root.point.up), whole(tube.base.up - tube.radius));
    });
    EXPECT_GT(waists, 0);
}

// The ridge roots' cast height lies in the band its Doxygen names: above the stow floor and below
// the small slot's right tube.
TEST(ThrusterRootsTest, EachSuitsRidgeRootHeightLiesBetweenTheStowFloorAndTheSmallTube) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit));
        std::size_t const s = static_cast<std::size_t>(suit);
        TubeArmGeometry const& tube =
            k_tube_rows[s].slots[static_cast<std::size_t>(StowSlot::k_small)]->right_tube;
        EXPECT_GT(k_ridge_root_up_mm[s], whole(suitGeometry(suit).stow_floor_up));
        EXPECT_LT(k_ridge_root_up_mm[s], whole(tube.base.up - tube.radius));
    }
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
        }
    }
}

// The seat form's surface samples and the depth read from them (defined below).
std::vector<V> seatSurface(suit::SuitType suit);
double seatDepthMm(suit::SuitType suit, std::span<V const> surface, V const& p);
// How far a depth read from the seat form's surface samples may overstate the true depth.
constexpr double k_seat_sample_slack_mm = 0.5;

TEST(ThrusterRootsTest, EveryCastRootSinksUnderTheDrawnSurfaceOfItsParts) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isFoot(pod) || isMain(pod)) return;
        std::vector<BodyPart> const parts = castParts(suit, pod);
        ASSERT_FALSE(parts.empty());
        V const p = mmOf(root.point);
        if (!isRidge(pod)) {
            EXPECT_NEAR(outsideMm(parts, p), -k_root_sink_mm, k_sink_tol_mm);
            return;
        }
        // The waist is cast onto the parts and the seat form: the sink under the nearer of the two
        // surfaces. The form's own value is a bound, so its depth is read from surface samples,
        // whose spacing adds a little slack.
        std::vector<V> const surface = seatSurface(suit);
        double const under = std::min(outsideMm(parts, p), -seatDepthMm(suit, surface, p));
        EXPECT_NEAR(under, -k_root_sink_mm, k_sink_tol_mm + k_seat_sample_slack_mm);
    });
}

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

TEST(ThrusterRootsTest, TangentsWithoutAKneeLeaveTheSurfaceOutward) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isFoot(pod)) return;
        if (isMain(pod)) return;
        std::vector<BodyPart> const parts = castParts(suit, pod);
        EXPECT_GT(dot(root.tangent, surfaceNormal(parts, mmOf(root.point))), 0.0);
    });
}

TEST(ThrusterRootsTest,
     TangentsWithoutAKneeStayWithinFortyFiveDegreesOfTheNozzleUnlessTheNormalPointsAway) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isMain(pod)) return;
        std::vector<BodyPart> const parts = castParts(suit, pod);
        V const point = mmOf(root.point);
        V const w = normalized(restNozzle(pod) - point);
        if (dot(surfaceNormal(parts, point), w) < k_normal_doubt) return;
        EXPECT_GE(dot(root.tangent, w), k_cos_45 - 1e-9);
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
            std::vector<TubeSample> const trunk =
                trunkAlong(pod, root, thrusterJetDirection(k, pod.side));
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

// The first sample a trunk's centre must lie outside the spine ridge from: a trunk rooted inside
// the ridge (every main, the heavy's shoulders in the anvil) grows out of it, every other starts
// outside.
std::size_t spineExitSample(suit::SuitType suit, ThrusterRoot const& root) {
    V const p = mmOf(root.point);
    return render3d::spineRidgeOutsideMm(suit, p.x, p.y, p.z) < 0.0 ? 3U : 0U;
}

TEST(ThrusterRootsTest, EveryMainRootLiesInsideTheSpineRidge) {
    int mains = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod)) return;
        ++mains;
        EXPECT_EQ(spineExitSample(suit, root), 3U);
    });
    EXPECT_GT(mains, 0);
}

TEST(ThrusterRootsTest, AtRestNoTrunkCentreLiesInsideTheSpineRidgePastItsExitSample) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        std::vector<TubeSample> const trunk = restTrunk(pod, root);
        for (std::size_t j = spineExitSample(suit, root); j < trunk.size(); ++j) {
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

// Calls `check(trunk)` for the rest trunk of a pod toward the idle axis and every allowed jet.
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
        check(trunkAlong(pod, root, thrusterJetDirection(k, pod.side)));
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

// Smoke: every trunk of every suit, composed as the header composes it, ends on its bell's back
// and, unless the exhaust points back at the stalk's start, its curve arrives along the axis.
TEST(ThrusterRootsTest, EveryTrunkEndsOnItsBellsBackAndArrivesAlongTheAxis) {
    double const cos_1_degree = std::cos(std::numbers::pi / 180.0);
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        std::vector<V> axes{k_thruster_idle_axis};
        U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if (((forbidden >> k) & 1U) == 0U) axes.push_back(thrusterJetDirection(k, pod.side));
        }
        V const start = mmOf(root.point);
        for (V const& axis : axes) {
            SCOPED_TRACE(::testing::Message()
                         << "axis " << axis.x << " " << axis.y << " " << axis.z);
            ThrusterStalk const stalk =
                thrusterStalk(start, root.tangent, mmOf(pod.center), axis,
                              k_pod_outlet_depth_share * whole(pod.radius),
                              k_thruster_stalk_radius_mm, root.arrival_reach_mm);
            std::vector<TubeSample> const trunk = trunkAlong(pod, root, axis);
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
                if (j < spineExitSample(suit, root)) continue;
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

TEST(ThrusterRootsTest, NoRidgeTrunkOfAnyAllowedJetEntersAStowSolid) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isRidge(pod)) return;
        std::vector<ArmLayoutStow> const stows =
            armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up);
        forEveryAllowedTrunk(suit, pod, root, [&](std::vector<TubeSample> const& trunk) {
            for (ArmLayoutStow const& stow : stows) {
                for (std::size_t s = 0; s < stow.solid_count; ++s) {
                    for (TubeSample const& sample : trunk) {
                        EXPECT_GE(boxDistanceMm(stow.solids[s], sample.center_mm), sample.radius_mm)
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

// The ridge pods of one side of `suit`, by rank: `|c.right|`, ties by index.
std::vector<std::size_t> ridgeRanks(suit::SuitType suit, ThrusterSide side) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (isRidge(pods[i]) && pods[i].side == side) order.push_back(i);
    }
    std::ranges::stable_sort(order, {},
                             [&](std::size_t i) { return std::abs(whole(pods[i].center.right)); });
    return order;
}

// The waist root is cast at lane `x_0 + k k_root_pitch_mm / 2` and height `u_r`, `k` its rank
// among the ridge pods of its side, then moved `k_root_sink_mm` along a normal and rounded. So it
// lies within that distance (plus rounding) of its lane and its height.
TEST(ThrusterRootsTest, EachWaistRootLiesInTheLaneItsRankAndSideChoose) {
    int waists = 0;
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        double const u_r = k_ridge_root_up_mm[static_cast<std::size_t>(suit)];
        double const x_0 = render3d::spineRidgeHalfWidthMm(suit, u_r) + k_root_flank_gap_mm;
        for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
            std::vector<std::size_t> const order = ridgeRanks(suit, side);
            for (std::size_t k = 0; k < order.size(); ++k) {
                if (pods[order[k]].role != ThrusterRole::k_waist) continue;
                ++waists;
                SCOPED_TRACE(::testing::Message()
                             << "suit " << static_cast<int>(suit) << " rank " << k);
                ThrusterRoot const& root = roots[order[k]];
                double const lane = x_0 + (static_cast<double>(k) * k_root_pitch_mm / 2.0);
                double const moved = k_root_sink_mm + 1.0;
                EXPECT_NEAR(std::abs(whole(root.point.right)), lane, moved);
                EXPECT_NEAR(whole(root.point.up), u_r, moved);
            }
        }
    }
    EXPECT_GT(waists, 0);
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

TEST(ThrusterRootsTest, OnlyAMainRootCapsItsArrivalReach) {
    forEveryRoot([](suit::SuitType, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isMain(pod)) {
            EXPECT_EQ(root.arrival_reach_mm, k_root_arrival_reach_mm);
        } else {
            EXPECT_EQ(root.arrival_reach_mm, std::numeric_limits<double>::infinity());
        }
    });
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
            forEveryAllowedTrunk(suit, pod, root, [&](std::vector<TubeSample> const& trunk) {
                for (ThrusterGeometry const& other : pods) {
                    if (&other == &pod) continue;
                    double const clear = k_thruster_stalk_radius_mm + whole(other.radius);
                    for (std::size_t j = 0; j < trunk.size(); ++j) {
                        EXPECT_GE(magnitude(trunk[j].center_mm - mmOf(other.center)), clear)
                            << "sample " << j;
                    }
                }
            });
        });
}

// --- the MERC stilt of a main pod ---

// One point of a stilt's axis: its parameter `s`, centre `S(s)` and radius `ρ(s)`.
struct StiltSample {
    double s;
    V at;
    double radius;
};

constexpr int k_stilt_steps = 64;

// The stilt from `point` to `c` as the header composes it, sampled at `k_stilt_steps + 1` points.
std::vector<StiltSample> restStilt(ThrusterGeometry const& pod, ThrusterRoot const& root) {
    V const from = mmOf(root.point);
    V const to = mmOf(pod.center);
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

double drawnPack(suit::SuitType suit, V const& p) {
    return render3d::packRidgeOutsideMm(suit, p.x, p.y, p.z);
}

TEST(ThrusterRootsTest, EveryMainStiltStartsInsideTheDrawnPack) {
    forEveryMainRoot([](suit::SuitType suit, ThrusterGeometry const&, ThrusterRoot const& root) {
        EXPECT_LT(drawnPack(suit, mmOf(root.point)), 0.0);
    });
}

TEST(ThrusterRootsTest, EveryMainStiltLeavesThePackByItsMidpointAndItsAxisStaysOutside) {
    forEveryMainRoot(
        [](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
            std::vector<StiltSample> const stilt = restStilt(pod, root);
            std::size_t exit = stilt.size();
            for (std::size_t i = 0; i < stilt.size() && stilt[i].s <= 0.5; ++i) {
                if (drawnPack(suit, stilt[i].at) >= stilt[i].radius) {
                    exit = i;
                    break;
                }
            }
            ASSERT_LT(exit, stilt.size()) << "the surface never clears the pack by the midpoint";
            for (std::size_t i = exit; i < stilt.size(); ++i) {
                EXPECT_GE(drawnPack(suit, stilt[i].at), 0.0) << "s " << stilt[i].s;
            }
        });
}

TEST(ThrusterRootsTest, EveryMainStiltClearsEverySmallCarrierStowSolid) {
    int checked = 0;
    forEveryMainRoot(
        [&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
            std::vector<ArmLayoutStow> const stows =
                armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up);
            for (ArmLayoutStow const& stow : stows) {
                if (stow.carrier != weapon::WeaponCategoryType::k_small) continue;
                for (std::size_t k = 0; k < stow.solid_count; ++k) {
                    ++checked;
                    for (StiltSample const& sample : restStilt(pod, root)) {
                        EXPECT_GE(boxDistanceMm(stow.solids[k], sample.at), sample.radius)
                            << "weapon " << static_cast<int>(stow.weapon) << " solid " << k << " s "
                            << sample.s;
                    }
                }
            }
        });
    EXPECT_GT(checked, 0);
}

TEST(ThrusterRootsTest, EveryMainStiltClearsEveryOtherOrb) {
    forEveryMainRoot(
        [](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
            std::vector<StiltSample> const stilt = restStilt(pod, root);
            for (ThrusterGeometry const& other : suitThrusters(suit)) {
                if (&other == &pod) continue;
                for (StiltSample const& sample : stilt) {
                    EXPECT_GE(magnitude(sample.at - mmOf(other.center)),
                              whole(other.radius) + sample.radius)
                        << "s " << sample.s;
                }
            }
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

TEST(ThrusterRootsTest, OnTheLightAndMediumEveryIdleMainTrunkBendsNoTighterThanItsRadius) {
    forEveryMainRoot(
        [](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
            if (suit == suit::SuitType::k_heavy) return;
            ThrusterStalk const stalk =
                thrusterStalk(mmOf(root.point), root.tangent, mmOf(pod.center),
                              k_thruster_idle_axis, k_pod_outlet_depth_share * whole(pod.radius),
                              k_thruster_stalk_radius_mm, root.arrival_reach_mm);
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

TEST(ThrusterRootsTest, AWaistOrShoulderLeadInStartsDeeperInTheBodyThanItsRoot) {
    int checked = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (pod.role != ThrusterRole::k_waist && pod.role != ThrusterRole::k_shoulder) return;
        ++checked;
        std::span<BodyPart const> const body = suitBody(suit);
        double const at_start = outsideMm(body, restLeadStart(root));
        EXPECT_LT(at_start, 0.0);
        EXPECT_LT(at_start, outsideMm(body, mmOf(root.point)));
    });
    EXPECT_GT(checked, 0);
}

}  // namespace
}  // namespace unbound::render
