// render/thruster_root.hpp against its Doxygen, on every suit, through the public body data: which
// bone each role rides, the main roots' band and order, the waist roots' band and row, the mirror,
// the sink under the drawn surface and the tangent's angle relations. Relations only: the suits are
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

// How far the root and knee of `pod` are lifted off the back (mm): the layer's height when `pod`
// has an odd rank by `|right|`, ties by index, among more than two ridge pods of its side.
double liftMm(suit::SuitType suit, ThrusterGeometry const& pod) {
    if (!isRidge(pod)) return 0.0;
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::size_t const index = static_cast<std::size_t>(&pod - pods.data());
    std::size_t rank = 0;
    std::size_t count = 0;
    for (std::size_t other = 0; other < pods.size(); ++other) {
        if (!isRidge(pods[other]) || pods[other].side != pod.side) continue;
        ++count;
        double const other_right = std::abs(whole(pods[other].center.right));
        double const own_right = std::abs(whole(pod.center.right));
        if (other_right < own_right || (other_right == own_right && other < index)) ++rank;
    }
    return count > 2 && rank % 2 == 1 ? k_root_layer_mm : 0.0;
}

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
// frame: one span from the root without a knee, the drop span and the stalk from the knee with one.
std::vector<TubeSample> trunkAlong(ThrusterGeometry const& pod, ThrusterRoot const& root,
                                   V const& axis) {
    double const depth = k_pod_outlet_depth_share * whole(pod.radius);
    std::vector<CubicSpan> spans;
    if (root.knee.has_value()) {
        V const down{0.0, 0.0, -1.0};
        V const knee = mmOf(*root.knee);
        spans.push_back(thrusterDropSpan(mmOf(root.point), root.tangent, knee, down));
        spans.push_back(
            thrusterStalk(knee, down, mmOf(pod.center), axis, depth, k_thruster_stalk_radius_mm)
                .curve);
    } else {
        spans.push_back(thrusterStalk(mmOf(root.point), root.tangent, mmOf(pod.center), axis, depth,
                                      k_thruster_stalk_radius_mm)
                            .curve);
    }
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

TEST(ThrusterRootsTest, OnlyMainRootsHaveAKnee) {
    forEveryRoot([](suit::SuitType, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        EXPECT_EQ(root.knee.has_value(), isMain(pod));
    });
}

// The knee clause is the rule's for a flat or lower-layer knee only; an upper-layer knee below
// the floor is checked by the shipped-suit test below.
TEST(ThrusterRootsTest,
     RidgeRootsLieBetweenTheStowFloorAndTheCarrierTubeAndFlatOrLowerKneesBelowTheFloor) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isRidge(pod)) return;
        TubeArmGeometry const& tube = k_tube_rows[static_cast<std::size_t>(suit)]
                                          .slots[static_cast<std::size_t>(StowSlot::k_small)]
                                          ->right_tube;
        MilliMeterI32 const floor = suitGeometry(suit).stow_floor_up;
        double const lift = liftMm(suit, pod);
        EXPECT_GT(whole(root.point.up), whole(floor) - lift);
        EXPECT_LT(whole(root.point.up), whole(tube.base.up - tube.radius) + lift);
        if (!isMain(pod)) return;
        ASSERT_TRUE(root.knee.has_value());
        if (lift == 0.0) EXPECT_LT(root.knee->up, floor);
    });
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

// Shipped suits, as found, not a consequence of the rule: an upper-layer knee lies below the floor.
TEST(ThrusterRootsTest, OnTheShippedSuitsEveryUpperLayerKneeLiesBelowTheFloor) {
    int upper = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod) || liftMm(suit, pod) == 0.0) return;
        ++upper;
        ASSERT_TRUE(root.knee.has_value());
        EXPECT_LT(root.knee->up, suitGeometry(suit).stow_floor_up);
    });
    EXPECT_GT(upper, 0);
}

// Shipped suits, as found, not a consequence of the rule (which orders the lanes, not the points).
TEST(ThrusterRootsTest, OnTheShippedSuitsPerSideRidgeRootsSpreadInTheOrderOfTheirPods) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
            std::vector<std::size_t> order;
            for (std::size_t i = 0; i < pods.size(); ++i) {
                if (isRidge(pods[i]) && pods[i].side == side) order.push_back(i);
            }
            std::ranges::stable_sort(
                order, {}, [&](std::size_t i) { return std::abs(whole(pods[i].center.right)); });
            for (std::size_t k = 1; k < order.size(); ++k) {
                EXPECT_LT(std::abs(whole(roots[order[k - 1]].point.right)),
                          std::abs(whole(roots[order[k]].point.right)))
                    << "suit " << static_cast<int>(suit) << " rank " << k;
            }
        }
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
            ASSERT_EQ(left.knee.has_value(), right.knee.has_value());
            if (!left.knee.has_value()) continue;
            EXPECT_EQ(left.knee->right, -right.knee->right);
            EXPECT_EQ(left.knee->forward, right.knee->forward);
            EXPECT_EQ(left.knee->up, right.knee->up);
        }
    }
}

// The seat form's surface samples and the depth read from them (defined below).
std::vector<V> seatSurface(suit::SuitType suit);
double seatDepthMm(suit::SuitType suit, std::span<V const> surface, V const& p);
// How far a depth read from the seat form's surface samples may overstate the true depth.
constexpr double k_seat_sample_slack_mm = 0.5;

TEST(ThrusterRootsTest, EveryRootSinksUnderTheDrawnSurfaceOfItsParts) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (isFoot(pod)) return;
        std::vector<BodyPart> const parts = castParts(suit, pod);
        ASSERT_FALSE(parts.empty());
        V const p = mmOf(root.point);
        if (!isRidge(pod)) {
            EXPECT_NEAR(outsideMm(parts, p), -k_root_sink_mm, k_sink_tol_mm);
            return;
        }
        // A ridge root is cast onto the parts and the seat form: the sink under the nearer of the
        // two surfaces, less the layer's lift. The form's own value is a bound, so its depth is
        // read from surface samples, whose spacing adds a little slack; a lifted root stands off
        // the parts it was cast onto and outside the form.
        std::vector<V> const surface = seatSurface(suit);
        double const lift = liftMm(suit, pod);
        if (lift > k_root_sink_mm) {
            EXPECT_NEAR(outsideMm(parts, p), lift - k_root_sink_mm, k_sink_tol_mm);
            EXPECT_EQ(seatDepthMm(suit, surface, p), 0.0);
            return;
        }
        double const under = std::min(outsideMm(parts, p), -seatDepthMm(suit, surface, p));
        EXPECT_NEAR(under, lift - k_root_sink_mm, k_sink_tol_mm + k_seat_sample_slack_mm);
    });
}

// A heel pod roots at the core foot box's centre on its side, inside that side's drawn foot, on
// its foot bone, with no knee and the tangent pointing from the point to the pod's centre.
TEST(ThrusterRootsTest, AHeelRootIsTheFootBoxCentreOnItsFootPointingAtThePod) {
    int heels = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isHeelThruster(pod.role)) return;
        ++heels;
        Bone const foot = pod.side == ThrusterSide::k_left ? Bone::k_left_foot : Bone::k_right_foot;
        EXPECT_EQ(root.bone, foot);
        EXPECT_EQ(root.bone, thrusterBone(pod));
        EXPECT_FALSE(root.knee.has_value());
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
            EXPECT_EQ(first[i].knee, second[i].knee);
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

// The drawn pack is the ridge, not the k_backpack landmark the test above reads. Only an
// upper-layer trunk's centre line may enter it, by the documented bound of the ridge's value.
double packSinkMaxMm(suit::SuitType suit, ThrusterGeometry const& pod) {
    return liftMm(suit, pod) > 0.0 ? k_root_pack_sink_max_mm : 0.0;
}

TEST(ThrusterRootsTest, AtRestNoTrunkCentreLiesInsideTheDrawnRidge) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        for (TubeSample const& sample : restTrunk(pod, root)) {
            V const& p = sample.center_mm;
            EXPECT_GE(render3d::packRidgeOutsideMm(suit, p.x, p.y, p.z), -packSinkMaxMm(suit, pod))
                << "arc " << sample.arc_mm;
        }
    });
}

TEST(ThrusterRootsTest, AtRestNoTrunkCentreLiesInsideTheSpineRidge) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        for (TubeSample const& sample : restTrunk(pod, root)) {
            V const& p = sample.center_mm;
            EXPECT_GE(render3d::spineRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0)
                << "arc " << sample.arc_mm;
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

TEST(ThrusterRootsTest, AnUpperLayerRootStandsLessThanOneStalkRadiusOffTheBack) {
    static_assert(k_thruster_stalk_radius_mm > k_root_layer_mm - k_root_sink_mm);
    SUCCEED();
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
        V const down{0.0, 0.0, -1.0};
        V const start = root.knee.has_value() ? mmOf(*root.knee) : mmOf(root.point);
        V const start_tangent = root.knee.has_value() ? down : root.tangent;
        for (V const& axis : axes) {
            SCOPED_TRACE(::testing::Message()
                         << "axis " << axis.x << " " << axis.y << " " << axis.z);
            ThrusterStalk const stalk = thrusterStalk(start, start_tangent, mmOf(pod.center), axis,
                                                      k_pod_outlet_depth_share * whole(pod.radius),
                                                      k_thruster_stalk_radius_mm);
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

TEST(ThrusterRootsTest, NoTrunkCentreOfAnyAllowedJetLiesInsideEitherRidge) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        forEveryAllowedTrunk(suit, pod, root, [&](std::vector<TubeSample> const& trunk) {
            for (TubeSample const& sample : trunk) {
                V const& p = sample.center_mm;
                EXPECT_GE(render3d::packRidgeOutsideMm(suit, p.x, p.y, p.z),
                          -packSinkMaxMm(suit, pod))
                    << "arc " << sample.arc_mm;
                EXPECT_GE(render3d::spineRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0)
                    << "arc " << sample.arc_mm;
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

// The least clearance (mm) of a frustum from `a` (radius `ra`) to `b` (radius `rb`) to the box,
// sampled along its axis: negative when the frustum enters it.
double frustumClearanceMm(WeaponBoxPose const& box, V const& a, double ra, V const& b, double rb) {
    double least = std::numeric_limits<double>::infinity();
    constexpr int k_steps = 64;
    for (int i = 0; i <= k_steps; ++i) {
        double const t = static_cast<double>(i) / k_steps;
        least = std::min(least, boxDistanceMm(box, a + (b - a) * t) - (ra + (rb - ra) * t));
    }
    return least;
}

TEST(ThrusterRootsTest, AMainPodsBentStiltStaysClearOfTheSmallStowsAtRest) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod)) return;
        ASSERT_TRUE(root.knee.has_value());
        V const start = mmOf(root.point);
        V const knee = mmOf(*root.knee);
        V const center = mmOf(pod.center);
        for (ArmLayoutStow const& stow : armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up)) {
            if (stow.carrier != weapon::WeaponCategoryType::k_small) continue;
            for (std::size_t s = 0; s < stow.solid_count; ++s) {
                SCOPED_TRACE(::testing::Message()
                             << "weapon " << static_cast<int>(stow.weapon) << " solid " << s);
                WeaponBoxPose const& box = stow.solids[s];
                EXPECT_GE(boxDistanceMm(box, start), k_thruster_stilt_root_radius_mm);
                EXPECT_GE(boxDistanceMm(box, knee), k_thruster_stilt_root_radius_mm);
                EXPECT_GE(frustumClearanceMm(box, start, k_thruster_stilt_root_radius_mm, knee,
                                             k_thruster_stilt_root_radius_mm),
                          0.0);
                EXPECT_GE(frustumClearanceMm(box, knee, k_thruster_stilt_root_radius_mm, center,
                                             k_thruster_stilt_tip_radius_mm),
                          0.0);
            }
        }
    });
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

TEST(ThrusterRootsTest, EveryMainKneeLiesOutsideTheSeatForm) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod)) return;
        ASSERT_TRUE(root.knee.has_value());
        V const knee = mmOf(*root.knee);
        EXPECT_GT(render3d::seatFormOutsideMm(suit, knee.x, knee.y, knee.z), 0.0);
    });
}

// Below the glutes' upper edge the knee is cast onto a glute and stands off it by the stand-off and
// its layer's lift, rounded to whole mm; the form's value is a lower bound of the distance, so it
// stays at or under.
TEST(ThrusterRootsTest, AMainKneeBelowTheGlutesTopStandsOffAGluteByTheStandOff) {
    int below = 0;
    forEveryRoot([&](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod)) return;
        render3d::SeatForm const s = render3d::seatForm(suit);
        V const knee = mmOf(*root.knee);
        if (knee.z >= s.center[2] + s.radii[2]) return;
        ++below;
        double const off = render3d::seatFormOutsideMm(suit, knee.x, knee.y, knee.z);
        EXPECT_GT(off, 0.0);
        double const stand = k_root_knee_stand_mm + liftMm(suit, pod);
        EXPECT_LE(off, stand + 1.0);
        std::vector<V> const surface = seatSurface(suit);
        double nearest = std::numeric_limits<double>::infinity();
        for (V const& x : surface) nearest = std::min(nearest, magnitude(x - knee));
        EXPECT_NEAR(nearest, stand, 1.5);
    });
    EXPECT_GT(below, 0);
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

TEST(ThrusterRootsTest, TheMediumIsFlatAndTheHeavyStackedOnEachSide) {
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        EXPECT_EQ(ridgeRanks(suit::SuitType::k_medium, side).size(), 2U);
        EXPECT_EQ(ridgeRanks(suit::SuitType::k_heavy, side).size(), 5U);
    }
}

// A ridge root is cast at lane `x_0 + k step` and height `u_r`, then moved `|lift -
// k_root_sink_mm|` along a normal and rounded; its knee is cast in the same lane and moved
// `k_root_knee_stand_mm + lift`. So each lies within that distance (plus rounding) of its lane and
// the root of its height; the lanes, `x_0 + k step`, rise strictly with rank.
TEST(ThrusterRootsTest, EachRidgeRootAndKneeLieInTheLaneTheirRankAndSideChoose) {
    int stacked = 0;
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        double const u_r = k_ridge_root_up_mm[static_cast<std::size_t>(suit)];
        double const x_0 = render3d::spineRidgeHalfWidthMm(suit, u_r) + k_root_flank_gap_mm;
        for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
            std::vector<std::size_t> const order = ridgeRanks(suit, side);
            double const step = order.size() > 2 ? k_root_pitch_mm / 2.0 : k_root_pitch_mm;
            if (order.size() > 2) ++stacked;
            for (std::size_t k = 0; k < order.size(); ++k) {
                SCOPED_TRACE(::testing::Message()
                             << "suit " << static_cast<int>(suit) << " rank " << k);
                ThrusterGeometry const& pod = pods[order[k]];
                ThrusterRoot const& root = roots[order[k]];
                double const lane = x_0 + (static_cast<double>(k) * step);
                double const lift = liftMm(suit, pod);
                double const moved = std::abs(lift - k_root_sink_mm) + 1.0;
                EXPECT_NEAR(std::abs(whole(root.point.right)), lane, moved);
                EXPECT_NEAR(whole(root.point.up), u_r, moved);
                if (!root.knee.has_value()) continue;
                EXPECT_NEAR(std::abs(whole(root.knee->right)), lane,
                            k_root_knee_stand_mm + lift + 1.0);
            }
        }
    }
    EXPECT_GT(stacked, 0);
}

// Shipped suits, as found, not a consequence of the rule (which orders the knee casts' heights).
TEST(ThrusterRootsTest, OnTheShippedSuitsEveryUpperKneeOfAStackedSideLiesAboveEveryLowerKnee) {
    int stacked = 0;
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
            std::vector<std::size_t> const order = ridgeRanks(suit, side);
            if (order.size() <= 2) continue;
            ++stacked;
            for (std::size_t lower = 0; lower < order.size(); lower += 2) {
                for (std::size_t upper = 1; upper < order.size(); upper += 2) {
                    std::optional<FrameOffsetMm> const& lk = roots[order[lower]].knee;
                    std::optional<FrameOffsetMm> const& uk = roots[order[upper]].knee;
                    if (!isMain(pods[order[lower]]) || !isMain(pods[order[upper]])) continue;
                    ASSERT_TRUE(lk.has_value());
                    ASSERT_TRUE(uk.has_value());
                    EXPECT_GT(uk->up, lk->up)
                        << "suit " << static_cast<int>(suit) << " ranks " << lower << " " << upper;
                }
            }
        }
    }
    EXPECT_GT(stacked, 0);
}

// The knee is cast at its layer's height and moved `k_root_knee_stand_mm + lift` along a normal,
// so its height stays within that distance of the cast height (plus rounding); on a stacked side
// the upper cast height lies `k_root_lower_knee_drop_mm - k_root_knee_drop_mm` above the lower.
TEST(ThrusterRootsTest, EachMainKneeSitsNearTheHeightItsLayerChooses) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod)) return;
        ASSERT_TRUE(root.knee.has_value());
        bool const stacked = ridgeRanks(suit, pod.side).size() > 2;
        double const lift = liftMm(suit, pod);
        double const drop =
            stacked && lift == 0.0 ? k_root_lower_knee_drop_mm : k_root_knee_drop_mm;
        double const cast = whole(suitGeometry(suit).stow_floor_up) - drop;
        EXPECT_NEAR(whole(root.knee->up), cast, k_root_knee_stand_mm + lift + 1.0);
    });
}

// The knee stands `k_root_knee_stand_mm + lift` off the surface it was cast onto: the drawn parts
// or the seat form, whichever is nearer; the form's distance is read from its surface samples.
TEST(ThrusterRootsTest, EachMainKneeStandsOffTheBackByItsLayersStandOff) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod)) return;
        ASSERT_TRUE(root.knee.has_value());
        V const knee = mmOf(*root.knee);
        double seat = std::numeric_limits<double>::infinity();
        for (V const& x : seatSurface(suit)) seat = std::min(seat, magnitude(x - knee));
        double const off = std::min(outsideMm(castParts(suit, pod), knee), seat);
        EXPECT_NEAR(off, k_root_knee_stand_mm + liftMm(suit, pod), 1.5);
    });
}

}  // namespace
}  // namespace unbound::render
