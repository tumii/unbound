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
    return pod.role == ThrusterRole::k_foot_rear || pod.role == ThrusterRole::k_foot_outer;
}
bool isMain(ThrusterGeometry const& pod) { return isMainThruster(pod.role); }
bool isWaist(ThrusterGeometry const& pod) { return pod.role == ThrusterRole::k_waist; }
bool isLowerBack(ThrusterGeometry const& pod) { return !isShoulder(pod) && !isFoot(pod); }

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
        } else if (isMain(pod)) {
            named = part.kind == BodyPartKind::k_chest || part.kind == BodyPartKind::k_abdomen ||
                    part.kind == BodyPartKind::k_pelvis || part.kind == BodyPartKind::k_yoke ||
                    part.kind == BodyPartKind::k_hip_joint;
        } else {
            named = part.kind == BodyPartKind::k_pelvis || part.kind == BodyPartKind::k_abdomen ||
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
    return sampleTube(spans, k_thruster_stalk_samples,
                      k_thruster_root_share * k_thruster_stalk_radius_mm,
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
        Bone const want = isShoulder(pod) || isMain(pod) ? Bone::k_chest
                          : isFoot(pod)                  ? thrusterBone(pod)
                                                         : Bone::k_pelvis;
        EXPECT_EQ(root.bone, want);
    });
}

TEST(ThrusterRootsTest, OnlyMainRootsHaveAKnee) {
    forEveryRoot([](suit::SuitType, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        EXPECT_EQ(root.knee.has_value(), isMain(pod));
    });
}

TEST(ThrusterRootsTest,
     MainRootsLieBetweenTheStowFloorAndTheCarrierTubeAndTheirKneesBelowTheFloor) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod)) return;
        TubeArmGeometry const& tube = k_tube_rows[static_cast<std::size_t>(suit)]
                                          .slots[static_cast<std::size_t>(StowSlot::k_small)]
                                          ->right_tube;
        MilliMeterI32 const floor = suitGeometry(suit).stow_floor_up;
        EXPECT_GT(root.point.up, floor);
        EXPECT_LT(root.point.up, tube.base.up - tube.radius);
        ASSERT_TRUE(root.knee.has_value());
        EXPECT_LT(root.knee->up, floor);
    });
}

TEST(ThrusterRootsTest, WaistRootsLieBetweenTheHipAndTheStowFloor) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isWaist(pod)) return;
        SuitGeometry const& geometry = suitGeometry(suit);
        EXPECT_GT(root.point.up, geometry.body_proportions.hip_up);
        EXPECT_LE(whole(root.point.up), whole(geometry.stow_floor_up) + k_root_sink_mm);
    });
}

TEST(ThrusterRootsTest, PerSideMainRootsSpreadInTheOrderOfTheirPods) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
            std::vector<std::size_t> order;
            for (std::size_t i = 0; i < pods.size(); ++i) {
                if (isMain(pods[i]) && pods[i].side == side) order.push_back(i);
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

// A lower-back pod of its side (mains included) with a lower centre puts a waist pod's root on the
// upper row.
bool isOnUpperRow(std::span<ThrusterGeometry const> pods, ThrusterGeometry const& pod) {
    return std::ranges::any_of(pods, [&](ThrusterGeometry const& other) {
        return isLowerBack(other) && other.side == pod.side && other.center.up < pod.center.up;
    });
}

TEST(ThrusterRootsTest, EachWaistRootSitsOnTheRowItsPodsHeightsChoose) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isWaist(pod)) return;
        double const upper = whole(suitGeometry(suit).stow_floor_up) - k_root_floor_margin_mm;
        double const row =
            isOnUpperRow(suitThrusters(suit), pod) ? upper : upper - k_root_stagger_mm;
        EXPECT_NEAR(whole(root.point.up), row, k_root_sink_mm + k_sink_tol_mm);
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
        std::vector<BodyPart> const parts = castParts(suit, pod);
        ASSERT_FALSE(parts.empty());
        V const p = mmOf(root.point);
        if (!isMain(pod)) {
            EXPECT_NEAR(outsideMm(parts, p), -k_root_sink_mm, k_sink_tol_mm);
            return;
        }
        // A main root is cast onto the parts and the seat form: the sink under the nearer of the
        // two surfaces. The form's own value is a bound, so its depth is read from surface samples,
        // whose spacing adds a little slack.
        std::vector<V> const surface = seatSurface(suit);
        double const under = std::min(outsideMm(parts, p), -seatDepthMm(suit, surface, p));
        EXPECT_NEAR(under, -k_root_sink_mm, k_sink_tol_mm + k_seat_sample_slack_mm);
    });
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
        std::span<BodyPart const> const body = suitBody(suit);
        for (TubeSample const& sample : restTrunk(pod, root)) {
            EXPECT_GE(outsideMm(body, sample.center_mm), -(sample.radius_mm + k_root_sink_mm))
                << "arc " << sample.arc_mm;
        }
    });
}

// The drawn pack is the ridge, not the k_backpack landmark the test above reads. The ridge's field
// is clamped, so depth cannot be read from it: the sign says whether a centre line enters it.
TEST(ThrusterRootsTest, AtRestNoTrunkCentreLiesInsideTheDrawnRidge) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        for (TubeSample const& sample : restTrunk(pod, root)) {
            V const& p = sample.center_mm;
            EXPECT_GE(render3d::packRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0)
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
                                    ThrusterRole::k_foot_rear, ThrusterRole::k_foot_outer}) {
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

TEST(ThrusterRootsTest, NoTrunkOfAnyAllowedJetRunsDeepInsideTheDrawnBody) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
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
                EXPECT_GE(render3d::packRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0)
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

TEST(ThrusterRootsTest, NoMainTrunkOfAnyAllowedJetEntersAStowSolid) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod)) return;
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

TEST(ThrusterRootsTest, MainTrunksOfOneSideOverlapAtMostTheAllowedDepthAtRest) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        for (std::size_t a = 0; a < pods.size(); ++a) {
            for (std::size_t b = a + 1; b < pods.size(); ++b) {
                if (!isMain(pods[a]) || !isMain(pods[b]) || pods[a].side != pods[b].side) continue;
                SCOPED_TRACE(::testing::Message()
                             << "suit " << static_cast<int>(suit) << " pods " << a << " " << b);
                std::vector<TubeSample> const ta = restTrunk(pods[a], roots[a]);
                std::vector<TubeSample> const tb = restTrunk(pods[b], roots[b]);
                double deepest = -std::numeric_limits<double>::infinity();
                for (TubeSample const& p : ta) {
                    for (TubeSample const& q : tb) {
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

TEST(ThrusterRootsTest, PerSideWaistRootsSpreadInTheOrderOfTheirPods) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
            std::vector<std::size_t> order;
            for (std::size_t i = 0; i < pods.size(); ++i) {
                if (isWaist(pods[i]) && pods[i].side == side) order.push_back(i);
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

TEST(ThrusterRootsTest, NoMainTrunkOfAnyAllowedJetRunsDeepInsideTheSeatForm) {
    forEveryRoot([](suit::SuitType suit, ThrusterGeometry const& pod, ThrusterRoot const& root) {
        if (!isMain(pod)) return;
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

// Below the glutes' upper edge the knee is cast onto a glute and stands off it by the stand-off,
// rounded to whole mm; the form's value is a lower bound of the distance, so it stays at or under.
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
        EXPECT_LE(off, k_root_knee_stand_mm + 1.0);
        std::vector<V> const surface = seatSurface(suit);
        double nearest = std::numeric_limits<double>::infinity();
        for (V const& x : surface) nearest = std::min(nearest, magnitude(x - knee));
        EXPECT_NEAR(nearest, k_root_knee_stand_mm, 1.5);
    });
    EXPECT_GT(below, 0);
}

}  // namespace
}  // namespace unbound::render
