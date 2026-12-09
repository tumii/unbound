/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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
#include <tuple>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/thruster_slide.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
MilliMeterF64 const k_len = 3000.0 * mm;
MilliMeterF64 const k_flame_len = MilliMeterF64{k_thruster_flame_length};

double toMm(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

std::size_t jetIndex(int out, int forward, int up) {
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        JetDirection const g = k_jet_directions[k];
        if (g.out == out && g.forward == forward && g.up == up) return k;
    }
    ADD_FAILURE() << "no jet direction";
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
            EXPECT_EQ(s.state.spawn.suit_type, suit);
            EXPECT_TRUE(s.state.live.body.jetting);
            EXPECT_EQ(s.state.live.body.grounded, pose.standing_target);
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

TEST(StowFitDepthTest, IsZeroOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(stowFitDepthMm(suit), 0) << suit::name(suit);
    }
}

// The least weaponBoxOutsideMm of `box` over a 2 mm grid on each of the six faces of `face_of`.
double leastOutsideOnFaceGrid(WeaponBoxPose const& box, WeaponBoxPose const& face_of) {
    double const h[3] = {face_of.half_extents.x.numerical_value_in(mm),
                         face_of.half_extents.y.numerical_value_in(mm),
                         face_of.half_extents.z.numerical_value_in(mm)};
    Vec3<double> const axis[3] = {face_of.right, face_of.up, face_of.forward};
    Vec3<double> const c{face_of.center.x.numerical_value_in(mm),
                         face_of.center.y.numerical_value_in(mm),
                         face_of.center.z.numerical_value_in(mm)};
    double least = std::numeric_limits<double>::infinity();
    for (int n = 0; n < 3; ++n) {
        int const a = (n + 1) % 3, b = (n + 2) % 3;
        for (double const sign : {-1.0, 1.0}) {
            for (double u = -h[a]; u <= h[a]; u += 2.0) {
                for (double v = -h[b]; v <= h[b]; v += 2.0) {
                    Vec3<double> const p = c + axis[n] * (sign * h[n]) + axis[a] * u + axis[b] * v;
                    least = std::min(least, weaponBoxOutsideMm(box, p));
                }
            }
        }
    }
    return least;
}

// Small and medium stows never overlap: on a 2 mm surface grid every small-carrier stow solid
// keeps at least k_stow_gap from every medium-carrier one, both ways round (k_tube_rows).
TEST(StowFitDepthTest, EverySmallStowSolidKeepsTheStowGapFromEveryMediumOneOnA2MmGrid) {
    double const gap = static_cast<double>(k_stow_gap.numerical_value_in(mm));
    for (suit::SuitType const suit : k_suits) {
        std::vector<ArmLayoutStow> const stows = armLayoutStows(suit);
        for (ArmLayoutStow const& s : stows) {
            if (s.carrier != weapon::WeaponCategoryType::k_small) continue;
            for (ArmLayoutStow const& m : stows) {
                if (m.carrier != weapon::WeaponCategoryType::k_medium) continue;
                for (std::size_t i = 0; i < s.solid_count; ++i) {
                    for (std::size_t j = 0; j < m.solid_count; ++j) {
                        SCOPED_TRACE(std::string(suit::name(suit)) + " small " +
                                     std::to_string(static_cast<int>(s.weapon)) + "/" +
                                     std::to_string(i) + " medium " +
                                     std::to_string(static_cast<int>(m.weapon)) + "/" +
                                     std::to_string(j));
                        EXPECT_GE(leastOutsideOnFaceGrid(s.solids[i], m.solids[j]), gap);
                        EXPECT_GE(leastOutsideOnFaceGrid(m.solids[j], s.solids[i]), gap);
                    }
                }
            }
        }
    }
}

TEST(StowFitDepthTest, IsZeroOnASuitWithoutBothCarriers) {
    for (suit::SuitType const suit : k_suits) {
        suit::WeaponCapacity const cap = suit::describe(suit).capacity;
        if (cap.small > 0 && cap.medium > 0) continue;
        EXPECT_EQ(stowFitDepthMm(suit), 0) << suit::name(suit);
    }
}

// --- suitThrusterStowViolations ---

/// \brief The documented sampling recomputed through the public pieces.
std::vector<WeaponBoxPose> rowStowSolids(suit::SuitType suit) {
    std::vector<WeaponBoxPose> solids;
    for (ArmLayoutStow const& stow : armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up)) {
        for (std::size_t j = 0; j < stow.solid_count; ++j) solids.push_back(stow.solids[j]);
    }
    return solids;
}

std::vector<FieldViolation> recomputedStowViolations(suit::SuitType suit, double length,
                                                     std::span<WeaponBoxPose const> solids) {
    std::vector<FieldViolation> out;
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    for (std::size_t i = 0; i < pods.size(); ++i) {
        ThrusterGeometry const& pod = pods[i];
        double const r = toMm(pod.radius);
        Vec3<double> const c{toMm(pod.center.right), toMm(pod.center.forward), toMm(pod.center.up)};
        U32 const mask = thrusterForbiddenMask(suit, pod.role);
        double const limit = (k_pod_outlet_radius_share * r) + k_thruster_clearance_margin_mm;
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if (((mask >> k) & 1U) != 0) continue;
            Vec3<double> const d = thrusterJetDirection(k, pod.side);
            Vec3<double> const slid = c + thrusterJetSlideMm(suit, pod.role, pod.side, k);
            for (std::size_t j = 0; j < solids.size(); ++j) {
                bool hit = false;
                double a = 0.0;
                while (true) {
                    Vec3<double> const pm = slid + (d * ((k_pod_outlet_depth_share * r) + a));
                    if (weaponBoxOutsideMm(solids[j], pm) < limit) hit = true;
                    if (hit || a >= length) break;
                    a = std::min(a + 10.0, length);
                }
                if (hit) out.push_back({i, k, FieldObstacleKind::k_stow, j});
            }
        }
    }
    return out;
}

constexpr double k_column_solid_out_mm = 200.0;
constexpr double k_column_solid_half_mm = 15.0;

// One axis-aligned cube per orb of `suit`, centred `k_column_solid_out_mm` along the flame of the
// orb's first allowed jet direction, out of its slid outlet. `directions` receives that direction.
std::vector<WeaponBoxPose> columnSolids(suit::SuitType suit, std::vector<std::size_t>* directions) {
    std::vector<WeaponBoxPose> solids;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        U32 const mask = thrusterForbiddenMask(suit, pod.role);
        std::size_t k = 0;
        while (k < k_jet_direction_count && ((mask >> k) & 1U) != 0) ++k;
        if (k == k_jet_direction_count) {
            ADD_FAILURE() << suit::name(suit) << " orb without an allowed direction";
            k = 0;
        }
        Vec3<double> const d = thrusterJetDirection(k, pod.side);
        Vec3<double> const c =
            Vec3<double>{toMm(pod.center.right), toMm(pod.center.forward), toMm(pod.center.up)} +
            thrusterJetSlideMm(suit, pod.role, pod.side, k) +
            (d * ((k_pod_outlet_depth_share * toMm(pod.radius)) + k_column_solid_out_mm));
        solids.push_back(WeaponBoxPose{
            .center = Vec3<Length>{c.x * mm, c.y * mm, c.z * mm},
            .forward = {0.0, 0.0, 1.0},
            .right = {1.0, 0.0, 0.0},
            .up = {0.0, 1.0, 0.0},
            .half_extents = Vec3<Length>{k_column_solid_half_mm * mm, k_column_solid_half_mm * mm,
                                         k_column_solid_half_mm * mm}});
        directions->push_back(k);
    }
    return solids;
}

TEST(SuitThrusterStowViolationsTest, IsTheDocumentedSamplingOverTheRowsStows) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<WeaponBoxPose> const solids = rowStowSolids(suit);
        for (double const length : {0.0, 250.0, 3000.0}) {
            std::vector<FieldViolation> const got = suitThrusterStowViolations(suit, length * mm);
            EXPECT_EQ(got, recomputedStowViolations(suit, length, solids))
                << suit::name(suit) << " length " << length;
        }
    }
}

TEST(SuitThrusterStowViolationsTest, IsTheDocumentedSamplingOverInjectedSolids) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<std::size_t> directions;
        std::vector<WeaponBoxPose> const solids = columnSolids(suit, &directions);
        for (double const length : {0.0, 250.0, 3000.0}) {
            std::vector<FieldViolation> const got =
                suitThrusterStowViolations(suit, length * mm, solids);
            EXPECT_EQ(got, recomputedStowViolations(suit, length, solids))
                << suit::name(suit) << " length " << length;
        }
    }
}

TEST(SuitThrusterStowViolationsTest, ASolidInAFlameColumnIsMet) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<std::size_t> directions;
        std::vector<WeaponBoxPose> const solids = columnSolids(suit, &directions);
        std::vector<FieldViolation> const got = suitThrusterStowViolations(suit, k_len, solids);
        EXPECT_FALSE(got.empty()) << suit::name(suit);
        for (std::size_t i = 0; i < solids.size(); ++i) {
            FieldViolation const expected{i, directions[i], FieldObstacleKind::k_stow, i};
            EXPECT_NE(std::find(got.begin(), got.end(), expected), got.end())
                << suit::name(suit) << " orb " << i;
        }
        EXPECT_TRUE(suitThrusterStowViolations(suit, k_len, {}).empty()) << suit::name(suit);
    }
}

TEST(SuitThrusterStowViolationsTest, IsSortedAndDeterministic) {
    auto const key = [](FieldViolation const& v) {
        return std::tuple{v.pod, v.direction, v.obstacle};
    };
    for (suit::SuitType const suit : k_suits) {
        std::vector<std::size_t> directions;
        std::vector<WeaponBoxPose> const solids = columnSolids(suit, &directions);
        std::vector<FieldViolation> const v = suitThrusterStowViolations(suit, k_len, solids);
        EXPECT_GT(v.size(), 1u) << suit::name(suit);
        EXPECT_EQ(v, suitThrusterStowViolations(suit, k_len, solids)) << suit::name(suit);
        for (std::size_t i = 1; i < v.size(); ++i) {
            EXPECT_LT(key(v[i - 1]), key(v[i])) << suit::name(suit) << " " << i;
        }
        for (FieldViolation const& f : v) EXPECT_EQ(f.kind, FieldObstacleKind::k_stow);
    }
}

TEST(SuitThrusterStowViolationsTest, ALongerFlameNeverMeetsFewerStows) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<std::size_t> directions;
        std::vector<WeaponBoxPose> const solids = columnSolids(suit, &directions);
        std::vector<FieldViolation> const shortest =
            suitThrusterStowViolations(suit, 0.0 * mm, solids);
        std::vector<FieldViolation> const shorter =
            suitThrusterStowViolations(suit, 250.0 * mm, solids);
        std::vector<FieldViolation> const longer = suitThrusterStowViolations(suit, k_len, solids);
        EXPECT_FALSE(shorter.empty()) << suit::name(suit);
        for (FieldViolation const& f : shortest) {
            EXPECT_NE(std::find(shorter.begin(), shorter.end(), f), shorter.end())
                << suit::name(suit) << " pod " << f.pod << " direction " << f.direction;
        }
        for (FieldViolation const& f : shorter) {
            EXPECT_NE(std::find(longer.begin(), longer.end(), f), longer.end())
                << suit::name(suit) << " pod " << f.pod << " direction " << f.direction;
        }
    }
}

// A root moved onto an allowed exhaust axis of a shoulder orb (slid as the jet slides), halfway
// along the flame out of its outlet, puts the socket in that flame.
TEST(ArmSocketFlameHitsTest, ARootOnAShoulderOrbsFlameAxisIsHit) {
    for (suit::SuitType const suit : k_suits) {
        bool tried = false;
        for (ThrusterGeometry const& orb : suitThrusters(suit)) {
            if (orb.role != ThrusterRole::k_shoulder || tried) continue;
            U32 const forbidden = thrusterForbiddenMask(suit, orb.role);
            for (std::size_t k = 0; k < k_jet_direction_count && !tried; ++k) {
                if ((forbidden >> k) & 1U) continue;
                tried = true;
                Vec3<double> const d = thrusterJetDirection(k, orb.side);
                Vec3<double> const slide = thrusterJetSlideMm(suit, orb.role, orb.side, k);
                double const out =
                    (k_pod_outlet_depth_share * orb.radius.numerical_value_in(mm)) +
                    (0.5 * static_cast<double>(k_thruster_flame_length.numerical_value_in(mm)));
                auto const at = [&](MilliMeterI32 c, double sk, double dk) {
                    return static_cast<I32>(
                               std::lround(c.numerical_value_in(mm) + sk + (dk * out))) *
                           mm;
                };
                FrameOffsetMm const root{.right = at(orb.center.right, slide.x, d.x),
                                         .forward = at(orb.center.forward, slide.y, d.y),
                                         .up = at(orb.center.up, slide.z, d.z)};
                EXPECT_GT(armSocketFlameHits(suit, root), 0u)
                    << suit::name(suit) << " direction " << k;
            }
        }
        EXPECT_TRUE(tried) << suit::name(suit);
    }
}

TEST(ArmSocketFlameHitsTest, IsZeroOnEveryRowsRootAndDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm const root = suitGeometry(suit).arm.root;
        EXPECT_EQ(armSocketFlameHits(suit, root), 0u) << suit::name(suit);
        FrameOffsetMm moved = root;
        moved.up = moved.up + 400 * mm;
        EXPECT_EQ(armSocketFlameHits(suit, moved), armSocketFlameHits(suit, moved));
    }
}

// --- the slid firing rule at the rest check pose ---

ThrusterClearance const& clearanceOf(suit::SuitType suit) {
    static std::array<ThrusterClearance, 3> const k_tables = {
        buildThrusterClearance(suit::SuitType::k_light, k_flame_len),
        buildThrusterClearance(suit::SuitType::k_medium, k_flame_len),
        buildThrusterClearance(suit::SuitType::k_heavy, k_flame_len)};
    return k_tables[static_cast<std::size_t>(suit)];
}

ThrusterCheckScene restScene(suit::SuitType suit) {
    std::vector<ThrusterCheckPose> const poses = thrusterCheckPoses();
    return thrusterCheckScene(suit, poses.front());
}

// The heavy upper main may fire its inward-back-down jet at the rest pose: every orb stands where
// that exhaust slides it, so the outer lower orb no longer blocks it.
TEST(ThrusterPodAllowsRestTest, TheHeavyUpperMainAllowsItsInwardBackDownJet) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    ThrusterCheckScene const scene = restScene(suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    ThrusterCheckFiring const posed =
        thrusterCheckFiring(suit, clearanceOf(suit), scene, 0, k_flame_len);
    std::vector<ThrusterPodInput> inputs;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        BoneFrame const& b = scene.torso.bones[static_cast<std::size_t>(thrusterBone(pods[i]))];
        inputs.push_back(
            {.center_mm = posed.centers[i], .right = b.right, .forward = b.forward, .up = b.up});
    }
    std::size_t const k = jetIndex(-1, -1, -1);
    std::size_t uppers = 0;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (pods[i].role != ThrusterRole::k_main_upper) continue;
        ++uppers;
        Vec3<double> const d = thrusterJetDirection(k, pods[i].side);
        Vec3<double> const v =
            (inputs[i].right * d.x) + (inputs[i].forward * d.y) + (inputs[i].up * d.z);
        EXPECT_TRUE(thrusterPodAllows(suit, clearanceOf(suit), inputs, i, v, k_flame_len))
            << "pod " << i;
    }
    EXPECT_EQ(uppers, 2u);
}

// Smoke: at the rest check pose on every suit, every main fires along the back-and-up exhaust
// itself (not a split member), and along the down-forward exhaust every main but the heavy's rear
// one (a field exception there).
TEST(ThrusterCheckFiringSmokeTest, EveryMainFiresBackUpAndDownForwardButTheExceptions) {
    std::size_t const back_up = jetIndex(0, -1, 1);
    std::size_t const down_forward = jetIndex(0, 1, -1);
    Vec3<double> const back_up_dir = normalized(Vec3<double>{0.0, -1.0, 1.0});
    Vec3<double> const down_forward_dir = normalized(Vec3<double>{0.0, 1.0, -1.0});
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterCheckScene const scene = restScene(suit);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        ThrusterCheckFiring const a =
            thrusterCheckFiring(suit, clearanceOf(suit), scene, back_up, k_flame_len);
        ThrusterCheckFiring const b =
            thrusterCheckFiring(suit, clearanceOf(suit), scene, down_forward, k_flame_len);
        ASSERT_EQ(a.count, pods.size());
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (!isMainThruster(pods[i].role)) continue;
            EXPECT_TRUE(a.fires[i].firing) << "back-up pod " << i;
            EXPECT_NEAR(magnitude(a.fires[i].axis - back_up_dir), 0.0, 1e-9) << "back-up pod " << i;
            bool const excepted =
                suit == suit::SuitType::k_heavy && pods[i].role == ThrusterRole::k_main_rear;
            if (excepted) continue;
            EXPECT_TRUE(b.fires[i].firing) << "down-forward pod " << i;
            EXPECT_NEAR(magnitude(b.fires[i].axis - down_forward_dir), 0.0, 1e-9)
                << "down-forward pod " << i;
        }
    }
}

}  // namespace
}  // namespace unbound
