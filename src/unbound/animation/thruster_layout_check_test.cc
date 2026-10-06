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
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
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

}  // namespace
}  // namespace unbound
