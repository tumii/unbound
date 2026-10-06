// thruster_layout_check.hpp (PLAN-compact-pods Design §Compactness, §Fired flames, §Keys): the
// distance helpers, the gap bounds, the capsule poke, the 9-pose check set and its scenes, the
// fired-flame hits, the stow fit, the coverage exemption and deficit, and the keys on the rows and
// on hand-moved candidates, from the header's Doxygen.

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
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
MilliMeterF64 const k_len = 3000.0 * mm;

double toMm(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

std::size_t jetIndex(int out, int forward, int up) {
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        JetDirection const g = k_jet_directions[k];
        if (g.out == out && g.forward == forward && g.up == up) return k;
    }
    ADD_FAILURE() << "no jet direction";
    return 0;
}

/// \brief The fired-flame hits of the table's candidate, once per suit.
std::vector<FiredFlameHit> const& rowHits(suit::SuitType suit) {
    static std::array<std::vector<FiredFlameHit>, 3> const k_hits = {
        thrusterFiredFlameHits(suit::SuitType::k_light,
                               suitThrusterCandidate(suit::SuitType::k_light), k_len),
        thrusterFiredFlameHits(suit::SuitType::k_medium,
                               suitThrusterCandidate(suit::SuitType::k_medium), k_len),
        thrusterFiredFlameHits(suit::SuitType::k_heavy,
                               suitThrusterCandidate(suit::SuitType::k_heavy), k_len)};
    return k_hits[static_cast<std::size_t>(suit)];
}

/// \brief The first right twin of a chest-borne pan-only (main) role, as its pair index.
std::size_t mainPair(ThrusterLayout const& layout) {
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        ThrusterRole const role = layout.right[q].role;
        if (role == ThrusterRole::k_main_upper || role == ThrusterRole::k_main_upper_outer ||
            role == ThrusterRole::k_main_lower_outer) {
            return q;
        }
    }
    return 0;
}

std::size_t yokedPair(ThrusterLayout const& layout) {
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        if (thrusterMountKind(layout.right[q].role) == ThrusterMountKind::k_yoked) return q;
    }
    ADD_FAILURE() << "no yoked pair";
    return 0;
}

ThrusterGeometry rightTwin(ThrusterCandidate const& c, std::size_t q) {
    return derivedThrusters(c.layout)[(2 * q) + 1];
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

// --- thrusterOrbGapMm, the gap bounds, the capsule poke ---

TEST(ThrusterOrbGapTest, IsZeroTouchingNegativeInsideAndIgnoresTheArms) {
    std::array<BodyPart, k_body_part_max> const body =
        buildBody(suitGeometry(suit::SuitType::k_medium).body_proportions);
    BodyPart pack{};
    BodyPart arm{};
    for (BodyPart const& part : body) {
        if (part.kind == BodyPartKind::k_backpack) pack = part;
        if (part.kind == BodyPartKind::k_upper_arm) arm = part;
    }
    MilliMeterI32 const r = 40 * mm;
    // On the pack's rear face, centred: the pack is the only obstacle near it.
    FrameOffsetMm const rear{.right = pack.a.right,
                             .forward = pack.a.forward - pack.half_extents.forward,
                             .up = pack.a.up};
    ThrusterGeometry pod{.center = rear,
                         .radius = r,
                         .side = ThrusterSide::k_right,
                         .role = ThrusterRole::k_main_lower};
    BodyPart arm_here = arm;
    arm_here.a = rear;
    arm_here.b = rear;
    arm_here.b.up += 10 * mm;
    std::array<BodyPart, 2> const parts = {pack, arm_here};
    pod.center.forward = rear.forward - r;
    EXPECT_NEAR(thrusterOrbGapMm(parts, pod), 0.0, 1e-6) << "touching";
    pod.center.forward = rear.forward - r + (5 * mm);
    EXPECT_NEAR(thrusterOrbGapMm(parts, pod), -5.0, 1e-6) << "entering";
    pod.center.forward = rear.forward - r - (12 * mm);
    EXPECT_NEAR(thrusterOrbGapMm(parts, pod), 12.0, 1e-6) << "the arm part is ignored";
}

TEST(ThrusterOrbGapBoundsTest, MinIsZeroForPanOnlyAndTheForksBoundForYoked) {
    for (ThrusterRole const role :
         {ThrusterRole::k_main_lower, ThrusterRole::k_main_upper, ThrusterRole::k_main_lower_outer,
          ThrusterRole::k_main_upper_outer, ThrusterRole::k_shoulder, ThrusterRole::k_hip,
          ThrusterRole::k_ankle_outer, ThrusterRole::k_ankle_inner}) {
        double const want = thrusterMountKind(role) == ThrusterMountKind::k_yoked
                                ? k_mount_orb_gap_mm + (2.5 * k_mount_fork_tube_mm)
                                : 0.0;
        EXPECT_DOUBLE_EQ(thrusterOrbGapMinMm(role), want) << static_cast<int>(role);
        if (thrusterMountKind(role) == ThrusterMountKind::k_yoked) {
            EXPECT_GT(thrusterOrbGapMinMm(role), 0.0);
        }
    }
}

TEST(ThrusterOrbGapBoundsTest, MaxIsTheRadiusButForTheShoulderWhichRestsOnItsJoint) {
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& body = suitGeometry(suit).body_proportions;
        MilliMeterI32 const r = 37 * mm;
        double const joint = toMm(body.shoulder_joint_radius) +
                             toMm(drawnInflation(BodyPartKind::k_shoulder_joint, body.inflation));
        for (ThrusterRole const role :
             {ThrusterRole::k_main_lower, ThrusterRole::k_hip, ThrusterRole::k_ankle_inner}) {
            EXPECT_DOUBLE_EQ(thrusterOrbGapMaxMm(role, r, body), 37.0);
        }
        EXPECT_DOUBLE_EQ(thrusterOrbGapMaxMm(ThrusterRole::k_shoulder, r, body), joint + 37.0);
        EXPECT_DOUBLE_EQ(thrusterShoulderRestUpMm(body, r), toMm(body.shoulder_up) + joint + 37.0);
    }
}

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

TEST(StowFitDeferredTest, IsTheHeavyOnly) {
    EXPECT_FALSE(stowFitDeferred(suit::SuitType::k_light));
    EXPECT_FALSE(stowFitDeferred(suit::SuitType::k_medium));
    EXPECT_TRUE(stowFitDeferred(suit::SuitType::k_heavy));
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
            EXPECT_EQ(s.state.suit_type, suit);
            EXPECT_TRUE(s.state.body.jetting);
            EXPECT_EQ(s.state.body.grounded, pose.standing_target);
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

// --- coverageExempt, thrusterCoverageDeficit ---

TEST(CoverageExemptTest, IsWorldForwardInTheTwoLeaningBackPosesOnly) {
    std::size_t const forward = jetIndex(0, 1, 0);
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCheckPose const& pose : thrusterCheckPoses()) {
            bool const leaning_back = std::string_view{pose.name} == "root_pitch-" ||
                                      std::string_view{pose.name} == "stand_view+89";
            for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
                EXPECT_EQ(coverageExempt(suit, pose, e), leaning_back && e == forward)
                    << suit::name(suit) << " " << pose.name << " " << e;
            }
        }
    }
}

TEST(ThrusterCoverageDeficitTest, IsZeroOnTheRows) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(thrusterCoverageDeficit(suit, suitThrusterCandidate(suit), k_len), 0u)
            << suit::name(suit);
    }
}

// --- thrusterFiredFlameHits ---

TEST(ThrusterFiredFlameHitsTest, AreSortedWithoutDuplicatesAndDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<FiredFlameHit> const& h = rowHits(suit);
        EXPECT_TRUE(std::is_sorted(h.begin(), h.end())) << suit::name(suit);
        EXPECT_EQ(std::adjacent_find(h.begin(), h.end()), h.end()) << suit::name(suit);
        for (FiredFlameHit const& x : h) {
            EXPECT_LT(x.pose, 9u);
            EXPECT_LT(x.exhaust, k_jet_direction_count);
            EXPECT_LT(x.pod, suitThrusters(suit).size());
        }
    }
    EXPECT_EQ(thrusterFiredFlameHits(suit::SuitType::k_light,
                                     suitThrusterCandidate(suit::SuitType::k_light), k_len),
              rowHits(suit::SuitType::k_light));
}

TEST(ThrusterFiredFlameHitsTest, NoFlameMeetsTheBodyAtRest) {
    for (suit::SuitType const suit : k_suits) {
        for (FiredFlameHit const& x : rowHits(suit)) {
            EXPECT_FALSE(x.pose == 0 && x.kind == FiredObstacle::k_body_part)
                << suit::name(suit) << " exhaust " << x.exhaust << " pod " << x.pod << " part "
                << x.obstacle;
        }
    }
}

TEST(ThrusterFiredFlameHitsTest, MountKindsArePanThroughHarness) {
    EXPECT_FALSE(isMountObstacle(FiredObstacle::k_body_part));
    EXPECT_FALSE(isMountObstacle(FiredObstacle::k_stow));
    for (FiredObstacle const k :
         {FiredObstacle::k_pan, FiredObstacle::k_connector, FiredObstacle::k_yoke,
          FiredObstacle::k_chest_base, FiredObstacle::k_socket, FiredObstacle::k_harness}) {
        EXPECT_TRUE(isMountObstacle(k)) << static_cast<int>(k);
    }
}

// The shoulder strut is raised until no fired shoulder flame meets the orb's own strut or yoke
// (developer 2026-10-06): on the rows no shoulder flame meets its own strut or yoke.
TEST(ThrusterFiredFlameHitsTest, NoShoulderFlameMeetsItsOwnStrutOrYokeOnTheRows) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (FiredFlameHit const& x : rowHits(suit)) {
            if (pods[x.pod].role != ThrusterRole::k_shoulder || x.obstacle != x.pod) continue;
            EXPECT_TRUE(x.kind != FiredObstacle::k_connector && x.kind != FiredObstacle::k_yoke)
                << suit::name(suit) << " pose " << x.pose << " exhaust " << x.exhaust << " pod "
                << x.pod << " kind " << static_cast<int>(x.kind);
        }
    }
}

TEST(ThrusterShoulderStrutRowTest, TheRowsStrutsAreTheirOwnStrutRowAndOnlyShoulderEntriesChange) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterCandidate const c = suitThrusterCandidate(suit);
        ThrusterMountRow const row = thrusterShoulderStrutRow(suit, c, k_len);
        EXPECT_EQ(row.pan_deg, c.mounts.pan_deg) << suit::name(suit);
        EXPECT_EQ(row.strut_deg, c.mounts.strut_deg) << suit::name(suit);
        EXPECT_TRUE(thrusterMountRowHolds(row, suit)) << suit::name(suit);
    }
}

// --- stowFitDepthMm ---

TEST(StowFitDepthTest, IsZeroOnTheLightAndTheMediumRows) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        EXPECT_EQ(stowFitDepthMm(suit, suitThrusterCandidate(suit)), 0) << suit::name(suit);
    }
    I64 const heavy =
        stowFitDepthMm(suit::SuitType::k_heavy, suitThrusterCandidate(suit::SuitType::k_heavy));
    EXPECT_GE(heavy, 0);
    std::printf("[measured] heavy stow fit depth %lld mm (deferred, D34)\n",
                static_cast<long long>(heavy));
}

TEST(StowFitDepthTest, GrowsWhenTheFloorRisesIntoTheMediumStowAndIsNeverNegative) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    ThrusterCandidate const row = suitThrusterCandidate(suit);
    BodyLandmarks const land = bodyLandmarks(row.body);
    std::size_t const q = mainPair(row.layout);
    I64 last = 0;
    bool grew = false;
    for (I32 lift = 0; lift <= 400; lift += 20) {
        ThrusterCandidate c = row;
        c.layout.right[q].center.up += lift * mm;
        if (c.layout.right[q].center.up + c.layout.pod_radius >= land.backpack_top) break;
        I64 const depth = stowFitDepthMm(suit, c);
        EXPECT_GE(depth, 0) << lift;
        EXPECT_GE(depth, last) << "a higher floor never fits better, lift " << lift;
        grew = grew || depth > 0;
        last = depth;
    }
    EXPECT_TRUE(grew) << "raising the small stow into the medium stow must cost";
    EXPECT_EQ(stowFitDepthMm(suit, row), 0) << "lowered back";
}

TEST(StowFitDepthTest, IsZeroOnASuitWithoutBothCarriers) {
    for (suit::SuitType const suit : k_suits) {
        suit::WeaponCapacity const cap = suit::describe(suit).capacity;
        if (cap.small > 0 && cap.medium > 0) continue;
        ThrusterCandidate c = suitThrusterCandidate(suit);
        c.layout.right[mainPair(c.layout)].center.up += 200 * mm;
        EXPECT_EQ(stowFitDepthMm(suit, c), 0) << suit::name(suit);
    }
}

// --- thrusterLayoutExcess, thrusterLayoutKeys ---

TEST(ThrusterLayoutKeysTest, TheRowsHaveNoExcessOnTheLightAndMedium) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterLayoutKeys const k = thrusterLayoutKeys(suit, suitThrusterCandidate(suit), k_len);
        std::printf("[measured] %s keys: excess %lld mount_hits %zu field_hits %zu score %lld\n",
                    std::string(suit::name(suit)).c_str(), static_cast<long long>(k.excess),
                    k.mount_hits, k.field_hits, static_cast<long long>(k.score));
        EXPECT_EQ(k.excess, thrusterLayoutExcess(suit, suitThrusterCandidate(suit), k_len));
        std::size_t mounts = 0;
        for (FiredFlameHit const& x : rowHits(suit)) mounts += isMountObstacle(x.kind) ? 1 : 0;
        EXPECT_EQ(k.mount_hits, mounts) << suit::name(suit);
        if (suit == suit::SuitType::k_heavy) continue;  // residual heavy excess: D34, measured
        EXPECT_EQ(k.excess, 0) << suit::name(suit);
    }
}

TEST(ThrusterLayoutExcessTest, ATwinMovedBeyondItsGapBoundRaisesTheExcessByTheOverrun) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterCandidate c = suitThrusterCandidate(suit);
        std::size_t const q = mainPair(c.layout);
        double const r = toMm(c.layout.pod_radius);
        std::array<BodyPart, k_body_part_max> const body = buildBody(c.body);
        // Straight back, away from the pack, until the gap overruns the bound `r` by 5 mm.
        double after = thrusterOrbGapMm(body, rightTwin(c, q));
        for (int k = 0; k < 200 && after - r < 5.0; ++k) {
            c.layout.right[q].center.forward -= 5 * mm;
            after = thrusterOrbGapMm(body, rightTwin(c, q));
        }
        ASSERT_GE(after - r, 5.0) << suit::name(suit) << " the move overruns the bound";
        EXPECT_GE(thrusterLayoutExcess(suit, c, k_len), static_cast<I64>(std::floor(after - r)))
            << suit::name(suit);
    }
}

TEST(ThrusterLayoutExcessTest, ATwinPushedIntoAStowRaisesTheExcess) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterCandidate const row = suitThrusterCandidate(suit);
        std::vector<ArmLayoutStow> const stows =
            armLayoutStowsAt(suit, derivedStowFloor(row.body, row.layout));
        if (stows.empty()) continue;
        ThrusterCandidate c = row;
        std::size_t const q = yokedPair(c.layout);
        WeaponBoxPose const& s = stows.front().solids[0];
        c.layout.right[q].center = {
            .right = 5 * mm,
            .forward = static_cast<I32>(std::lround(s.center.y.numerical_value_in(mm))) * mm,
            .up = static_cast<I32>(std::lround(s.center.z.numerical_value_in(mm))) * mm};
        EXPECT_GT(thrusterLayoutExcess(suit, c, k_len), thrusterLayoutExcess(suit, row, k_len))
            << suit::name(suit);
    }
}

TEST(ThrusterLayoutExcessTest, APackAboveItsCapCostsAtLeastTheOverrun) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterCandidate c = suitThrusterCandidate(suit);
        MilliMeterI32 const d = 25 * mm;
        c.body.backpack_bottom_up = k_pack_bottom_up_cap[toUnderlying(suit)] + d;
        EXPECT_GE(thrusterLayoutExcess(suit, c, k_len), I64{25}) << suit::name(suit);
    }
}

TEST(ThrusterLayoutKeysTest, ATwinMovedOneMillimetreCloserLowersTheScoreByZeroOrOne) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ThrusterCandidate const row = suitThrusterCandidate(suit);
    std::array<BodyPart, k_body_part_max> const body = buildBody(row.body);
    std::size_t const q = mainPair(row.layout);
    double const before = thrusterOrbGapMm(body, rightTwin(row, q));
    ASSERT_GT(before, 1.0) << "the twin stands off its host";
    ThrusterCandidate best = row;
    double best_gap = before;
    for (FrameOffsetMm const& step :
         {FrameOffsetMm{.right = 1 * mm, .forward = 0 * mm, .up = 0 * mm},
          FrameOffsetMm{.right = -1 * mm, .forward = 0 * mm, .up = 0 * mm},
          FrameOffsetMm{.right = 0 * mm, .forward = 1 * mm, .up = 0 * mm},
          FrameOffsetMm{.right = 0 * mm, .forward = -1 * mm, .up = 0 * mm},
          FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = 1 * mm},
          FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = -1 * mm}}) {
        ThrusterCandidate c = row;
        c.layout.right[q].center.right += step.right;
        c.layout.right[q].center.forward += step.forward;
        c.layout.right[q].center.up += step.up;
        double const gap = thrusterOrbGapMm(body, rightTwin(c, q));
        if (gap < best_gap) {
            best_gap = gap;
            best = c;
        }
    }
    ASSERT_LT(best_gap, before);
    I64 const a = thrusterLayoutKeys(suit, row, k_len).score;
    I64 const b = thrusterLayoutKeys(suit, best, k_len).score;
    EXPECT_TRUE(a - b == 0 || a - b == 1) << a << " -> " << b;
}

// --- thrusterExcessTerms ---

/// \brief Per suit: the row, the row with its first main twin 12 mm further back, and the row with
///   the pack 25 mm above its cap.
std::vector<ThrusterCandidate> excessCandidates(suit::SuitType suit) {
    ThrusterCandidate const row = suitThrusterCandidate(suit);
    ThrusterCandidate back = row;
    back.layout.right[0].center.forward -= 12 * mm;
    ThrusterCandidate high = row;
    high.body.backpack_bottom_up = k_pack_bottom_up_cap[toUnderlying(suit)] + (25 * mm);
    return {row, back, high};
}

bool isMainRole(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_upper_outer;
}

I64 ceilPositive(double v) { return v > 0.0 ? static_cast<I64>(std::ceil(v)) : 0; }

I64 sumOf(ThrusterExcessTerms const& t) {
    I64 sum = t.pack_cap + t.stow_fit + t.coverage;
    for (ThrusterTwinExcess const& w : t.twins) {
        sum += w.gap_high + w.gap_low + w.poke + w.stow_keep_out + w.mount_stow + w.strut_body +
               w.shoulder_rest + w.main_height;
    }
    return sum;
}

TEST(ThrusterExcessTermsTest, TotalIsTheSumOfEveryTermAndTheLayoutExcess) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCandidate const& c : excessCandidates(suit)) {
            ThrusterExcessTerms const t = thrusterExcessTerms(suit, c, k_len);
            EXPECT_EQ(t.total(), sumOf(t)) << suit::name(suit);
            EXPECT_EQ(t.total(), thrusterLayoutExcess(suit, c, k_len)) << suit::name(suit);
            EXPECT_EQ(t.total(), thrusterLayoutKeys(suit, c, k_len).excess) << suit::name(suit);
        }
    }
}

// Each term as documented: one entry per right twin in table order; C1's gap terms against the
// bounds, the capsule poke, the stow keep-out, the shoulder rest band, the main height cap, the
// pack cap, the stow fit (0 when deferred) and the coverage deficit; every term >= 0, the
// role-specific terms 0 for the other roles.
TEST(ThrusterExcessTermsTest, EachTermIsItsDocumentedQuantity) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCandidate const& c : excessCandidates(suit)) {
            SCOPED_TRACE(suit::name(suit));
            ThrusterExcessTerms const t = thrusterExcessTerms(suit, c, k_len);
            std::array<BodyPart, k_body_part_max> const body = buildBody(c.body);
            std::vector<ThrusterMount> const mounts = thrusterMounts(suit, c, k_len);
            std::vector<ArmLayoutStow> const stows =
                armLayoutStowsAt(suit, derivedStowFloor(c.body, c.layout));
            EXPECT_EQ(t.pack_cap,
                      std::max(I64{0}, static_cast<I64>((c.body.backpack_bottom_up -
                                                         k_pack_bottom_up_cap[toUnderlying(suit)])
                                                            .numerical_value_in(mm))));
            EXPECT_EQ(t.stow_fit, stowFitDeferred(suit) ? 0 : stowFitDepthMm(suit, c));
            EXPECT_EQ(t.coverage, static_cast<I64>(thrusterCoverageDeficit(suit, c, k_len)));
            ASSERT_EQ(t.twins.size(), c.layout.pair_count);
            for (std::size_t q = 0; q < c.layout.pair_count; ++q) {
                SCOPED_TRACE(q);
                ThrusterTwinExcess const& w = t.twins[q];
                ThrusterGeometry const orb = rightTwin(c, q);
                EXPECT_EQ(w.role, c.layout.right[q].role);
                double const gap = thrusterOrbGapMm(body, orb);
                EXPECT_EQ(w.gap_high,
                          ceilPositive(gap - thrusterOrbGapMaxMm(w.role, orb.radius, c.body)));
                EXPECT_EQ(w.gap_low, ceilPositive(thrusterOrbGapMinMm(w.role) - gap));
                EXPECT_EQ(w.poke, thrusterCapsulePokeMm(suit, orb));
                ThrusterMount const& mount = mounts[(2 * q) + 1];
                double const rho = mount.kind == ThrusterMountKind::k_yoked ? yokeBoundMm(mount)
                                                                            : toMm(orb.radius);
                double nearest = std::numeric_limits<double>::infinity();
                Vec3<double> const centre{toMm(orb.center.right), toMm(orb.center.forward),
                                          toMm(orb.center.up)};
                for (ArmLayoutStow const& s : stows) {
                    for (std::size_t j = 0; j < s.solid_count; ++j) {
                        nearest = std::min(nearest, weaponBoxOutsideMm(s.solids[j], centre));
                    }
                }
                EXPECT_EQ(w.stow_keep_out, stows.empty() ? 0 : ceilPositive(rho - nearest));
                EXPECT_GE(w.mount_stow, 0);
                EXPECT_GE(w.strut_body, 0);
                if (mount.kind != ThrusterMountKind::k_yoked) EXPECT_EQ(w.strut_body, 0);
                if (w.role == ThrusterRole::k_shoulder) {
                    double const rest = thrusterShoulderRestUpMm(c.body, orb.radius);
                    double const up = toMm(orb.center.up);
                    EXPECT_EQ(w.shoulder_rest,
                              ceilPositive(std::max(0.0, rest - up) +
                                           std::max(0.0, up - rest - k_shoulder_rest_margin_mm)));
                } else {
                    EXPECT_EQ(w.shoulder_rest, 0);
                }
                if (isMainRole(w.role)) {
                    EXPECT_EQ(w.main_height,
                              ceilPositive(toMm(orb.center.up) -
                                           toMm(k_main_thruster_up_cap[toUnderlying(suit)][q])));
                } else {
                    EXPECT_EQ(w.main_height, 0);
                }
            }
        }
    }
}

TEST(ThrusterExcessTermsTest, AMainTwinRaisedAboveItsCapCostsTheOverrunInItsMainHeight) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterCandidate c = suitThrusterCandidate(suit);
        std::size_t q = c.layout.pair_count;
        for (std::size_t k = 0; k < c.layout.pair_count; ++k) {
            if (isMainRole(c.layout.right[k].role)) {
                q = k;
                break;
            }
        }
        ASSERT_LT(q, c.layout.pair_count) << suit::name(suit);
        c.layout.right[q].center.up = k_main_thruster_up_cap[toUnderlying(suit)][q] + (7 * mm);
        EXPECT_EQ(thrusterExcessTerms(suit, c, k_len).twins[q].main_height, 7) << suit::name(suit);
    }
}

// On the light and medium rows every term is 0. On the heavy rows the only non-zero term is the
// shoulder twin's `mount_stow` (orchestrator D34, measured: the heavy's stows are deferred to
// PLAN-high-base-short-arm).
TEST(ThrusterExcessTermsTest, OnTheRowsOnlyTheHeavyShouldersMountStowIsNonZero) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterExcessTerms const t = thrusterExcessTerms(suit, suitThrusterCandidate(suit), k_len);
        EXPECT_EQ(t.pack_cap, 0);
        EXPECT_EQ(t.stow_fit, 0);
        EXPECT_EQ(t.coverage, 0);
        for (ThrusterTwinExcess const& w : t.twins) {
            SCOPED_TRACE(static_cast<int>(w.role));
            EXPECT_EQ(w.gap_high, 0);
            EXPECT_EQ(w.gap_low, 0);
            EXPECT_EQ(w.poke, 0);
            EXPECT_EQ(w.stow_keep_out, 0);
            EXPECT_EQ(w.strut_body, 0);
            EXPECT_EQ(w.shoulder_rest, 0);
            EXPECT_EQ(w.main_height, 0);
            bool const demoted =
                suit == suit::SuitType::k_heavy && w.role == ThrusterRole::k_shoulder;
            if (demoted) {
                std::printf("[measured] heavy shoulder mount_stow %lld mm (D34)\n",
                            static_cast<long long>(w.mount_stow));
                EXPECT_GE(w.mount_stow, 0);
            } else {
                EXPECT_EQ(w.mount_stow, 0);
            }
        }
    }
}

// --- thrusterFiredFlameHits: the connector's owner ---

/// \brief The rest-frame point (mm) of world point `p` (mm) carried by bone `b` of `torso`.
Vec3<double> restPoint(suit::SuitType suit, SkeletonPose const& torso, Bone b,
                       Vec3<double> const& p) {
    BoneFrame const& f = torso.bones[toUnderlying(b)];
    Vec3<double> const d =
        p - Vec3<double>{f.origin.x.numerical_value_in(mm), f.origin.y.numerical_value_in(mm),
                         f.origin.z.numerical_value_in(mm)};
    FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(b)];
    return {toMm(joint.right) + dot(d, f.right), toMm(joint.forward) + dot(d, f.forward),
            toMm(joint.up) + dot(d, f.up)};
}

/// \brief The connector capsule's signed distance (mm) at rest-frame point `x`; +infinity without
///   a connector.
double connectorMm(ThrusterMount const& m, Vec3<double> const& x) {
    if (!m.connector) return std::numeric_limits<double>::infinity();
    Vec3<double> const a{(*m.connector)[0][0], (*m.connector)[0][1], (*m.connector)[0][2]};
    Vec3<double> const b{(*m.connector)[1][0], (*m.connector)[1][1], (*m.connector)[1][2]};
    Vec3<double> const ab = b - a;
    double const s = std::clamp(dot(x - a, ab) / dot(ab, ab), 0.0, 1.0);
    return magnitude(x - (a + (ab * s))) - m.connector_radius_mm;
}

/// \brief How many connector hits the documented rule gives and how many of them the check reports.
struct ConnectorJudgement {
    std::size_t hits = 0;
    std::size_t reported = 0;
};

/// \brief Rebuilds the `k_connector` hits of candidate `c` from the documented sampling of
///   `thrusterFiredFlameHits` (owner `m`'s connector capsule in its bone's rest frame, the firing
///   pod's own one as `max(connector, r - |x - c_i|)`), for the owners `m != i` (`own` false) or
///   `m == i` (`own` true), and expects each one judged (more than 1e-6 mm from the threshold)
///   reported exactly when the rule hits.
ConnectorJudgement judgeConnectorHits(suit::SuitType suit, ThrusterCandidate const& c, bool own) {
    double const length = k_len.numerical_value_in(mm);
    std::vector<ThrusterCheckPose> const poses = thrusterCheckPoses();
    auto const all = derivedThrusters(c.layout);
    std::size_t const n = thrusterEntries(c.layout);
    std::span<ThrusterGeometry const> const pods = std::span(all).first(n);
    ThrusterClearance const clearance = buildThrusterClearance(buildBody(c.body), pods, k_len);
    std::vector<ThrusterMount> const mounts = thrusterMounts(suit, c, k_len);
    std::vector<FiredFlameHit> const hits = thrusterFiredFlameHits(suit, c, k_len);
    double const r = toMm(c.layout.pod_radius);
    ConnectorJudgement out;
    for (std::size_t p = 0; p < poses.size(); ++p) {
        ThrusterCheckScene const scene = thrusterCheckScene(suit, poses[p]);
        for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
            ThrusterCheckFiring const f = thrusterCheckFiring(suit, c, clearance, scene, e, k_len);
            for (std::size_t i = 0; i < f.count; ++i) {
                if (!f.fires[i].firing) continue;
                for (std::size_t m = 0; m < n; ++m) {
                    if ((m == i) != own || !mounts[m].connector) continue;
                    Bone const bone = thrusterBone(pods[m]);
                    Vec3<double> const centre{mounts[m].center[0], mounts[m].center[1],
                                              mounts[m].center[2]};
                    double slack = std::numeric_limits<double>::infinity();
                    std::size_t worst = 0;
                    for (std::size_t j = 0;; ++j) {
                        double const a_j = std::min(10.0 * static_cast<double>(j), length);
                        Vec3<double> const x = restPoint(
                            suit, scene.torso, bone,
                            f.centers[i] +
                                (f.fires[i].axis * ((k_pod_outlet_depth_share * r) + a_j)));
                        double d = connectorMm(mounts[m], x);
                        if (own) d = std::max(d, r - magnitude(x - centre));
                        double const s_j =
                            d - (thrusterFlameRadiusMm(c.layout.pod_radius, a_j, length) +
                                 k_thruster_clearance_margin_mm);
                        if (s_j < slack) {
                            slack = s_j;
                            worst = j;
                        }
                        if (a_j >= length) break;
                    }
                    if (std::fabs(slack) <= 1e-6) continue;
                    FiredFlameHit const h{.pose = p,
                                          .exhaust = e,
                                          .pod = i,
                                          .kind = FiredObstacle::k_connector,
                                          .obstacle = m};
                    bool const reported = std::binary_search(hits.begin(), hits.end(), h);
                    EXPECT_EQ(reported, slack < 0.0)
                        << suit::name(suit) << " " << poses[p].name << " exhaust " << e << " pod "
                        << i << " connector of pod " << m << ": slack " << slack << " mm at sample "
                        << worst;
                    if (slack < 0.0) {
                        ++out.hits;
                        out.reported += reported ? 1 : 0;
                    }
                }
            }
        }
    }
    return out;
}

// A fired flame that crosses another pod's connector is reported as `k_connector` with that
// connector's owner. No flame of the rows does, so the case is built by hand: the first main
// twin moved beside the strut of a yoked twin (whose mount depends only on its own orb, the body
// and the row), at a few offsets.
TEST(ThrusterFiredFlameHitsTest, AFlameCrossingAnotherPodsConnectorNamesItsOwner) {
    std::size_t hits = 0;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterCandidate const row = suitThrusterCandidate(suit);
        EXPECT_EQ(judgeConnectorHits(suit, row, false).hits, 0u) << "the rows have none";
        std::size_t const y = yokedPair(row.layout);
        std::size_t const q = mainPair(row.layout);
        ThrusterMount const strut = thrusterMounts(suit, row, k_len)[(2 * y) + 1];
        ASSERT_TRUE(strut.connector.has_value());
        double const step = toMm(row.layout.pod_radius) + strut.connector_radius_mm + 15.0;
        std::array<double, 3> mid{};
        for (std::size_t k = 0; k < 3; ++k) {
            mid[k] = ((*strut.connector)[0][k] + (*strut.connector)[1][k]) / 2.0;
        }
        for (std::array<double, 3> const& dir :
             {std::array<double, 3>{0, 0, 1}, std::array<double, 3>{0, 0, -1},
              std::array<double, 3>{0, 1, 0}, std::array<double, 3>{0, -1, 0},
              std::array<double, 3>{1, 0, 0}, std::array<double, 3>{-1, 0, 0}}) {
            ThrusterCandidate c = row;
            c.layout.right[q].center = {
                .right = static_cast<I32>(std::lround(mid[0] + (step * dir[0]))) * mm,
                .forward = static_cast<I32>(std::lround(mid[1] + (step * dir[1]))) * mm,
                .up = static_cast<I32>(std::lround(mid[2] + (step * dir[2]))) * mm};
            if (c.layout.right[q].center.right <= 0 * mm) continue;
            hits += judgeConnectorHits(suit, c, false).hits;
        }
    }
    std::printf("[measured] constructed flames crossing another pod's connector: %zu\n", hits);
    EXPECT_GT(hits, 0u) << "no constructed flame crossed another pod's connector";
}

// The firing pod's own connector counts only outside its own ball, by the documented
// `max(connector, r - |x - c_i|)` at every sample, on the rows.
TEST(ThrusterFiredFlameHitsTest, AFlameMeetsItsOwnConnectorByTheOwnBallRule) {
    for (suit::SuitType const suit : k_suits) {
        ConnectorJudgement const j = judgeConnectorHits(suit, suitThrusterCandidate(suit), true);
        std::printf("[measured] %s own-connector hits by the rule %zu, reported %zu\n",
                    std::string(suit::name(suit)).c_str(), j.hits, j.reported);
    }
}

}  // namespace
}  // namespace unbound
